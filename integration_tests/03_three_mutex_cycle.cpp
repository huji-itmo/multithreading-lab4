#include <pthread.h>
#include <cstdio>

static pthread_mutex_t mutex_a = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mutex_b = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mutex_c = PTHREAD_MUTEX_INITIALIZER;

static void perform_locked_operation(pthread_mutex_t *first_target, pthread_mutex_t *second_target) {
  pthread_mutex_lock(first_target);
  pthread_mutex_lock(second_target);
  pthread_mutex_unlock(second_target);
  pthread_mutex_unlock(first_target);
}

static void *thread_worker_ab(void *) {
  perform_locked_operation(&mutex_a, &mutex_b);
  return nullptr;
}

static void *thread_worker_bc(void *) {
  perform_locked_operation(&mutex_b, &mutex_c);
  return nullptr;
}

static void *thread_worker_ca(void *) {
  perform_locked_operation(&mutex_c, &mutex_a);
  return nullptr;
}

int main() {
  pthread_t reusable_thread;
  pthread_create(&reusable_thread, nullptr, thread_worker_ab, nullptr);
  pthread_join(reusable_thread, nullptr);
  pthread_create(&reusable_thread, nullptr, thread_worker_bc, nullptr);
  pthread_join(reusable_thread, nullptr);
  pthread_create(&reusable_thread, nullptr, thread_worker_ca, nullptr);
  pthread_join(reusable_thread, nullptr);

  printf("done\n");
  return 0;
}
