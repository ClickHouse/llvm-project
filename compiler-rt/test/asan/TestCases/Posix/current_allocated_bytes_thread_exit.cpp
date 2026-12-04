// RUN: %clangxx_asan -O0 %s -pthread -o %t && %run %t
// RUN: %clangxx_asan -O2 %s -pthread -o %t && %run %t
// REQUIRES: stable-runtime

// While a thread exits, __sanitizer_get_current_allocated_bytes() must count
// its statistics exactly once: dropping a thread that freed another thread's
// memory over-reads, and so does counting twice a thread that allocated memory
// another thread frees later.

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

void *allocate_block(void *arg) { return malloc(kNumBlocks * kBlockSize); }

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
      printf("After freeing iteration %d: %zu\n", iter, max_seen.load());
      return 1;
    }
  }
  const size_t alloc_limit = limit + kNumBlocks * kBlockSize;
  for (int iter = 0; iter < kNumIterations; iter++) {
    pthread_t allocator;
    void *ptr;
    assert(0 == pthread_create(&allocator, 0, allocate_block, 0));
    assert(0 == pthread_join(allocator, &ptr));
    free(ptr);
    if (max_seen.load() > alloc_limit) {
      printf("After allocating iteration %d: %zu\n", iter, max_seen.load());
      return 1;
    }
  }
  stop.store(true);
  for (int i = 0; i < kNumPollers; i++)
    assert(0 == pthread_join(pollers[i], 0));
  printf("Success after %d iterations\n", kNumIterations);
  return 0;
}
