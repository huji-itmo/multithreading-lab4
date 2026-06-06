#include "sanitizer.h"
#include "debug.h"

#include <algorithm>
#include <deque>
#include <utility>

#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

namespace deadlock_detector {

bool MutexLockOrderGraph::DoesEdgeExist(uintptr_t from_mutex_address,
                                        uintptr_t to_mutex_address) const {
  auto adjacency_iterator = adjacency_dictionary_.find(from_mutex_address);
  return adjacency_iterator != adjacency_dictionary_.end() &&
         adjacency_iterator->second.count(to_mutex_address) != 0;
}

bool MutexLockOrderGraph::DoesPathExist(
    uintptr_t source_mutex_address, uintptr_t destination_mutex_address) const {
  if (source_mutex_address == destination_mutex_address) {
    return true;
  }
  std::unordered_set<uintptr_t> visited_vertices;
  std::deque<uintptr_t> traversal_queue;
  traversal_queue.push_back(source_mutex_address);
  visited_vertices.insert(source_mutex_address);
  while (!traversal_queue.empty()) {
    uintptr_t current_vertex = traversal_queue.front();
    traversal_queue.pop_front();
    auto adjacency_iterator = adjacency_dictionary_.find(current_vertex);
    if (adjacency_iterator == adjacency_dictionary_.end()) {
      continue;
    }
    for (uintptr_t neighbor_vertex : adjacency_iterator->second) {
      if (neighbor_vertex == destination_mutex_address) {
        return true;
      }
      if (visited_vertices.insert(neighbor_vertex).second) {
        traversal_queue.push_back(neighbor_vertex);
      }
    }
  }
  return false;
}

std::vector<uintptr_t> MutexLockOrderGraph::ComputeShortestPath(
    uintptr_t source_mutex_address, uintptr_t destination_mutex_address) const {
  std::unordered_map<uintptr_t, uintptr_t> parent_map;
  std::deque<uintptr_t> traversal_queue;
  traversal_queue.push_back(source_mutex_address);
  parent_map[source_mutex_address] = source_mutex_address;
  bool destination_reached =
      (source_mutex_address == destination_mutex_address);
  while (!traversal_queue.empty() && !destination_reached) {
    uintptr_t current_vertex = traversal_queue.front();
    traversal_queue.pop_front();
    auto adjacency_iterator = adjacency_dictionary_.find(current_vertex);
    if (adjacency_iterator == adjacency_dictionary_.end()) {
      continue;
    }
    for (uintptr_t neighbor_vertex : adjacency_iterator->second) {
      if (parent_map.insert({neighbor_vertex, current_vertex}).second) {
        if (neighbor_vertex == destination_mutex_address) {
          destination_reached = true;
          break;
        }
        traversal_queue.push_back(neighbor_vertex);
      }
    }
  }
  if (!destination_reached) {
    return {};
  }
  std::vector<uintptr_t> constructed_path;
  for (uintptr_t current_node = destination_mutex_address;;
       current_node = parent_map[current_node]) {
    constructed_path.push_back(current_node);
    if (current_node == source_mutex_address) {
      break;
    }
  }
  std::reverse(constructed_path.begin(), constructed_path.end());
  return constructed_path;
}

std::vector<uintptr_t>
MutexLockOrderGraph::RetrieveCycle(uintptr_t from_mutex_address,
                                   uintptr_t to_mutex_address) const {
  if (from_mutex_address == to_mutex_address) {
    return {};
  }
  std::vector<uintptr_t> reverse_path_segment =
      ComputeShortestPath(to_mutex_address, from_mutex_address);
  if (reverse_path_segment.empty()) {
    return {};
  }
  std::vector<uintptr_t> full_cycle;
  full_cycle.reserve(reverse_path_segment.size() + 1);
  full_cycle.push_back(from_mutex_address);
  for (uintptr_t path_vertex : reverse_path_segment) {
    full_cycle.push_back(path_vertex);
  }
  return full_cycle;
}

bool MutexLockOrderGraph::RegisterLockAcquisitionOrder(
    uintptr_t from_mutex_address, uintptr_t to_mutex_address) {
  if (from_mutex_address == to_mutex_address) {
    return false;
  }
  bool cycle_detected = DoesPathExist(to_mutex_address, from_mutex_address);
  adjacency_dictionary_[from_mutex_address].insert(to_mutex_address);
  adjacency_dictionary_.emplace(to_mutex_address,
                                std::unordered_set<uintptr_t>{});
  return cycle_detected;
}

std::size_t MutexLockOrderGraph::GetVertexCount() const {
  return adjacency_dictionary_.size();
}

void MutexLockOrderGraph::ResetGraph() { adjacency_dictionary_.clear(); }

} // namespace deadlock_detector

using LockFunction = int (*)(pthread_mutex_t *);

LockFunction real_mutex_lock_function = nullptr;
LockFunction real_mutex_trylock_function = nullptr;
LockFunction real_mutex_unlock_function = nullptr;

pthread_mutex_t internal_state_mutex = PTHREAD_MUTEX_INITIALIZER;

constexpr int deadlock_termination_code = 1;
bool should_abort_on_deadlock_detection = true;

thread_local bool hook_reentry_guard = false;

std::atomic<int> next_thread_identifier{0};
thread_local int current_thread_identifier = -1;

thread_local std::vector<uintptr_t> *currently_held_mutexes_storage = nullptr;

struct ObservedEdgeInformation {
  int thread_identifier = 0;
  std::vector<void *> captured_backtrace_frames;
};

deadlock_detector::MutexLockOrderGraph &AccessGlobalLockGraph() {
  static deadlock_detector::MutexLockOrderGraph *global_graph_instance =
      new deadlock_detector::MutexLockOrderGraph();
  return *global_graph_instance;
}

std::map<std::pair<uintptr_t, uintptr_t>, ObservedEdgeInformation> &
AccessGlobalEdgeMetadata() {
  static auto *global_edge_metadata_storage =
      new std::map<std::pair<uintptr_t, uintptr_t>, ObservedEdgeInformation>();
  return *global_edge_metadata_storage;
}

void ResolveRealMutexFunctions() {
  if (real_mutex_lock_function == nullptr) {
    real_mutex_lock_function =
        reinterpret_cast<LockFunction>(dlsym(RTLD_NEXT, "pthread_mutex_lock"));
  }
  if (real_mutex_trylock_function == nullptr) {
    real_mutex_trylock_function = reinterpret_cast<LockFunction>(
        dlsym(RTLD_NEXT, "pthread_mutex_trylock"));
  }
  if (real_mutex_unlock_function == nullptr) {
    real_mutex_unlock_function = reinterpret_cast<LockFunction>(
        dlsym(RTLD_NEXT, "pthread_mutex_unlock"));
  }
}

int AcquireCurrentThreadIdentifier() {
  if (current_thread_identifier < 0) {
    current_thread_identifier = next_thread_identifier.fetch_add(1);
  }
  return current_thread_identifier;
}

std::vector<uintptr_t> &AccessCurrentlyHeldMutexes() {
  if (currently_held_mutexes_storage == nullptr) {
    currently_held_mutexes_storage = new std::vector<uintptr_t>();
  }
  return *currently_held_mutexes_storage;
}

void LockInternalStateMutex() {
  ResolveRealMutexFunctions();
  real_mutex_lock_function(&internal_state_mutex);
}

void UnlockInternalStateMutex() {
  real_mutex_unlock_function(&internal_state_mutex);
}

void ReportDetectedDeadlockCycle(const std::vector<uintptr_t> &cycle_vertices) {
  fprintf(stderr, "\n=== DEADLOCK DETECTED ===\n");

  for (std::size_t edge_index = 0; edge_index + 1 < cycle_vertices.size();
       ++edge_index) {
    uintptr_t source_mutex = cycle_vertices[edge_index];
    uintptr_t target_mutex = cycle_vertices[edge_index + 1];
    fprintf(stderr, "  %zx -> %zx\n", static_cast<std::size_t>(source_mutex),
            static_cast<std::size_t>(target_mutex));
    auto edge_metadata_iterator =
        AccessGlobalEdgeMetadata().find({source_mutex, target_mutex});
    if (edge_metadata_iterator != AccessGlobalEdgeMetadata().end()) {
      fprintf(stderr, "    first by thread #%d:\n",
              edge_metadata_iterator->second.thread_identifier);
      captured_line(edge_metadata_iterator->second.captured_backtrace_frames);
    }
  }
  fprintf(stderr, "  (closes at %zx)\n",
          static_cast<std::size_t>(cycle_vertices.front()));
  fflush(stderr);
}

void RecordLockAcquisitionEdge(uintptr_t held_mutex_address,
                               uintptr_t acquired_mutex_address) {
  std::vector<uintptr_t> detected_cycle;
  LockInternalStateMutex();
  if (!AccessGlobalLockGraph().DoesEdgeExist(held_mutex_address,
                                             acquired_mutex_address)) {
    bool cycle_introduced =
        AccessGlobalLockGraph().RegisterLockAcquisitionOrder(
            held_mutex_address, acquired_mutex_address);

    ObservedEdgeInformation fresh_edge_information;
    fresh_edge_information.thread_identifier = AcquireCurrentThreadIdentifier();
    void *raw_backtrace_frames[32];
    int captured_frame_count = backtrace(raw_backtrace_frames, 32);
    for (int frame_offset = 2; frame_offset < captured_frame_count;
         ++frame_offset) {
      fresh_edge_information.captured_backtrace_frames.push_back(
          raw_backtrace_frames[frame_offset]);
    }
    AccessGlobalEdgeMetadata().emplace(
        std::make_pair(held_mutex_address, acquired_mutex_address),
        std::move(fresh_edge_information));

    if (cycle_introduced) {
      detected_cycle = AccessGlobalLockGraph().RetrieveCycle(
          held_mutex_address, acquired_mutex_address);
    }
  }
  bool deadlock_found = !detected_cycle.empty();
  if (deadlock_found) {
    ReportDetectedDeadlockCycle(detected_cycle);
  }
  UnlockInternalStateMutex();

  if (deadlock_found && should_abort_on_deadlock_detection) {
    std::_Exit(deadlock_termination_code);
  }
}

void HandleMutexAcquired(uintptr_t acquired_mutex_address) {
  std::vector<uintptr_t> &held_mutexes = AccessCurrentlyHeldMutexes();
  for (uintptr_t currently_held_mutex : held_mutexes) {
    if (currently_held_mutex != acquired_mutex_address) {
      RecordLockAcquisitionEdge(currently_held_mutex, acquired_mutex_address);
    }
  }
  held_mutexes.push_back(acquired_mutex_address);
}

void HandleMutexReleased(uintptr_t released_mutex_address) {
  std::vector<uintptr_t> &held_mutexes = AccessCurrentlyHeldMutexes();
  for (auto reverse_iterator = held_mutexes.rbegin();
       reverse_iterator != held_mutexes.rend(); ++reverse_iterator) {
    if (*reverse_iterator == released_mutex_address) {
      held_mutexes.erase(std::next(reverse_iterator).base());
      return;
    }
  }
}

__attribute__((constructor)) void InitializeSanitizerLibrary() {
  ResolveRealMutexFunctions();
  should_abort_on_deadlock_detection =
      (getenv("SANITIZER_NO_ABORT") == nullptr);
}

extern "C" {

int pthread_mutex_lock(pthread_mutex_t *target_mutex) {
  ResolveRealMutexFunctions();
  if (hook_reentry_guard) {
    return real_mutex_lock_function(target_mutex);
  }
  hook_reentry_guard = true;
  HandleMutexAcquired(reinterpret_cast<uintptr_t>(target_mutex));
  hook_reentry_guard = false;

  int system_call_result = real_mutex_lock_function(target_mutex);

  if (system_call_result != 0) {
    hook_reentry_guard = true;
    HandleMutexReleased(reinterpret_cast<uintptr_t>(target_mutex));
    hook_reentry_guard = false;
  }
  return system_call_result;
}

int pthread_mutex_trylock(pthread_mutex_t *target_mutex) {
  ResolveRealMutexFunctions();
  if (hook_reentry_guard) {
    return real_mutex_trylock_function(target_mutex);
  }
  int system_call_result = real_mutex_trylock_function(target_mutex);
  if (system_call_result == 0) {
    hook_reentry_guard = true;
    HandleMutexAcquired(reinterpret_cast<uintptr_t>(target_mutex));
    hook_reentry_guard = false;
  }
  return system_call_result;
}

int pthread_mutex_unlock(pthread_mutex_t *target_mutex) {
  ResolveRealMutexFunctions();
  if (hook_reentry_guard) {
    return real_mutex_unlock_function(target_mutex);
  }
  hook_reentry_guard = true;
  HandleMutexReleased(reinterpret_cast<uintptr_t>(target_mutex));
  hook_reentry_guard = false;
  return real_mutex_unlock_function(target_mutex);
}
}
