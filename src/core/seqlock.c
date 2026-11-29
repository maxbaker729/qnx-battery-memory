#define _POSIX_C_SOURCE 199309L  /* nanosleep */
#include "seqlock.h"

#include <errno.h>
#include <string.h>
#include <time.h>

void seq_begin(_Atomic uint32_t *seq) {
    atomic_fetch_add_explicit(seq, 1, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
}

void seq_end(_Atomic uint32_t *seq) { atomic_fetch_add_explicit(seq, 1, memory_order_release); }

void seq_writer_recover(_Atomic uint32_t *seq) {
    if (atomic_load_explicit(seq, memory_order_relaxed) & 1) atomic_fetch_add_explicit(seq, 1, memory_order_release);
}

int seq_read(_Atomic uint32_t *seq, void *dst, const void *src, size_t n, int max_tries) {
    const struct timespec pause = {0, 1000000};
    for (int i = 0; i < max_tries; i++) {
        uint32_t a = atomic_load_explicit(seq, memory_order_acquire);
        if (!(a & 1)) {
            memcpy(dst, src, n);
            atomic_thread_fence(memory_order_acquire);
            if (atomic_load_explicit(seq, memory_order_relaxed) == a) return 0;
        }
        nanosleep(&pause, NULL);
    }
    return -EAGAIN;
}
