// RUN: %clangxx_asan -O0 %s -pthread -o %t && %run %t
// RUN: %clangxx_asan -O2 %s -pthread -o %t && %run %t
// REQUIRES: stable-runtime

// A thread that frees memory allocated by another thread must stay counted in
// __sanitizer_get_current_allocated_bytes() while it exits.

#include <assert.h>
#include <atomic>
#include <pthread.h>
#include <sanitizer/allocator_interface.h>
#include <stdio.h>
#include <stdlib.h>

const size_t kBlockSize = 1UL << 20;
const int kNumBlocks = 64;
const int kNumPollers = 2;
const int kNumIterations = 200;

static std::atomic<void *> slot;
static std::atomic<bool> stop;
static std::atomic<size_t> max_seen;

void *poll_stats(void *arg) {
  while (!stop.load()) {
    size_t used = __sanitizer_get_current_allocated_bytes();
    size_t prev = max_seen.load();
    while (used > prev && !max_seen.compare_exchange_weak(prev, used)) {
    }
  }
  return 0;
}

void *free_blocks(void *arg) {
  for (int i = 0; i < kNumBlocks; i++) {
    void *ptr;
    while (!(ptr = slot.load())) {
    }
    free(ptr);
    slot.store(nullptr);
  }
  return 0;
}

int main() {
  size_t used_mem = __sanitizer_get_current_allocated_bytes();
  printf("Before: %zu\n", used_mem);
  const size_t limit = used_mem + 3 * kBlockSize;
  pthread_t pollers[kNumPollers];
  for (int i = 0; i < kNumPollers; i++)
    assert(0 == pthread_create(&pollers[i], 0, poll_stats, 0));
  for (int iter = 0; iter < kNumIterations; iter++) {
    pthread_t freer;
    assert(0 == pthread_create(&freer, 0, free_blocks, 0));
    for (int i = 0; i < kNumBlocks; i++) {
      while (slot.load()) {
      }
      slot.store(malloc(kBlockSize));
    }
    assert(0 == pthread_join(freer, 0));
    if (max_seen.load() > limit) {
      printf("After iteration %d: %zu\n", iter, max_seen.load());
      return 1;
    }
  }
  stop.store(true);
  for (int i = 0; i < kNumPollers; i++)
    assert(0 == pthread_join(pollers[i], 0));
  printf("Success after %d iterations\n", kNumIterations);
  return 0;
}
