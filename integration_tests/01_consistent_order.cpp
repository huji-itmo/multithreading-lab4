#include <pthread.h>
#include <cstdio>

static pthread_mutex_t first_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t second_mutex = PTHREAD_MUTEX_INITIALIZER;

static void *thread_routine(void *) {
  for (int repetition = 0; repetition < 100; ++repetition) {
    pthread_mutex_lock(&first_mutex);
    pthread_mutex_lock(&second_mutex);
    pthread_mutex_unlock(&second_mutex);
    pthread_mutex_unlock(&first_mutex);
  }
  return nullptr;
}

int main() {
  pthread_t thread_one;
  pthread_t thread_two;
  pthread_create(&thread_one, nullptr, thread_routine, nullptr);
  pthread_create(&thread_two, nullptr, thread_routine, nullptr);
  pthread_join(thread_one, nullptr);
  pthread_join(thread_two, nullptr);
  printf("done\n");
  return 0;
}
