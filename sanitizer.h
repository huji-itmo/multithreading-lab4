#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace deadlock_detector {

class MutexLockOrderGraph {
public:
  bool RegisterLockAcquisitionOrder(uintptr_t from_mutex_address,
                                    uintptr_t to_mutex_address);
  bool DoesEdgeExist(uintptr_t from_mutex_address,
                     uintptr_t to_mutex_address) const;
  bool DoesPathExist(uintptr_t source_mutex_address,
                     uintptr_t destination_mutex_address) const;
  std::vector<uintptr_t> RetrieveCycle(uintptr_t from_mutex_address,
                                       uintptr_t to_mutex_address) const;
  std::size_t GetVertexCount() const;
  void ResetGraph();

private:
  std::vector<uintptr_t>
  ComputeShortestPath(uintptr_t source_mutex_address,
                      uintptr_t destination_mutex_address) const;
  std::unordered_map<uintptr_t, std::unordered_set<uintptr_t>>
      adjacency_dictionary_;
};

} // namespace deadlock_detector
