#include <pthread.h>
#include <cstdio>

static pthread_mutex_t mutex_a = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mutex_b = PTHREAD_MUTEX_INITIALIZER;

static void *acquire_a_then_b(void *) {
  pthread_mutex_lock(&mutex_a);
  pthread_mutex_lock(&mutex_b);
  pthread_mutex_unlock(&mutex_b);
  pthread_mutex_unlock(&mutex_a);
  return nullptr;
}

static void *acquire_b_then_a(void *) {
  pthread_mutex_lock(&mutex_b);
  pthread_mutex_lock(&mutex_a);
  pthread_mutex_unlock(&mutex_a);
  pthread_mutex_unlock(&mutex_b);
  return nullptr;
}

int main() {
  pthread_t background_thread;
  pthread_create(&background_thread, nullptr, acquire_a_then_b, nullptr);
  pthread_join(background_thread, nullptr);

  pthread_create(&background_thread, nullptr, acquire_b_then_a, nullptr);
  pthread_join(background_thread, nullptr);

  printf("done\n");
  return 0;
}
