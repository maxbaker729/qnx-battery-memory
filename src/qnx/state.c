#include "state.h"

#include <string.h>
#include <time.h>

#include "common.h"

struct battery_state *state_map(int create) {
    struct battery_state *s = shm_map(STATE_SHM, sizeof *s, create);
    if (s && create) memset(s, 0, sizeof *s);
    return s;
}

/* Odd while a write is in progress. */
void seq_begin(_Atomic uint32_t *seq) {
    atomic_fetch_add_explicit(seq, 1, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
}

void seq_end(_Atomic uint32_t *seq) { atomic_fetch_add_explicit(seq, 1, memory_order_release); }

/* A reader that caught a write half-way sleeps instead of spinning: on one
 * CPU a higher-priority reader spinning would never let the writer finish. */
static void seq_copy(_Atomic uint32_t *seq, void *dst, const void *src, size_t n) {
    const struct timespec pause = {0, 1000000};
    for (;;) {
        uint32_t a = atomic_load_explicit(seq, memory_order_acquire);
        if (!(a & 1)) {
            memcpy(dst, src, n);
            atomic_thread_fence(memory_order_acquire);
            if (atomic_load_explicit(seq, memory_order_relaxed) == a) return;
        }
        nanosleep(&pause, NULL);
    }
}

void state_read_guard(struct battery_state *s, struct guard_part *out) {
    seq_copy(&s->g_seq, out, &s->g, sizeof *out);
}

void state_read_learner(struct battery_state *s, struct learner_part *out) {
    seq_copy(&s->l_seq, out, &s->l, sizeof *out);
}
