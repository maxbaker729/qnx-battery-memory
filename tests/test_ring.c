#include <errno.h>
#include <stdlib.h>

#include "ring.h"
#include "test.h"

static struct reading nth(uint64_t i) {
    return (struct reading){i, (uint32_t)i, PHASE_DISCHARGE, 3.7f, -2.0f, 25.0f};
}

static ring *make(size_t cap) { return ring_init(malloc(ring_bytes(cap)), cap); }

TEST(ring_order) {
    ring *q = make(8);
    for (uint64_t i = 0; i < 5; i++) { struct reading r = nth(i); ring_push(q, &r); }
    uint64_t cur = 0;
    struct reading out;
    for (uint64_t i = 0; i < 5; i++) {
        CHECK(ring_read(q, &cur, &out) == 0);
        CHECK(out.t_ms == i);
    }
    CHECK(ring_read(q, &cur, &out) == -EAGAIN);
    free(q);
}

TEST(ring_overflow_counts_drops_never_blocks) {
    ring *q = make(4);
    uint64_t cur = 0;
    for (uint64_t i = 0; i < 10; i++) { struct reading r = nth(i); ring_push(q, &r); }  /* never blocks */
    struct reading out;
    while (ring_read(q, &cur, &out) == 0) {}
    CHECK(ring_drops(q) == 6);  /* the reader missed 0..5 */
    free(q);
}

TEST(ring_no_drops_when_reader_keeps_up) {
    ring *q = make(4);
    uint64_t cur = 0;
    struct reading out;
    for (uint64_t i = 0; i < 100; i++) {  /* wraps the ring 25 times */
        struct reading r = nth(i);
        ring_push(q, &r);
        CHECK(ring_read(q, &cur, &out) == 0 && out.t_ms == i);
    }
    CHECK(ring_drops(q) == 0);
    free(q);
}

TEST(ring_slow_reader_skips_to_oldest_valid) {
    ring *q = make(4);
    uint64_t cur = 0;
    for (uint64_t i = 0; i < 10; i++) { struct reading r = nth(i); ring_push(q, &r); }
    struct reading out;
    CHECK(ring_read(q, &cur, &out) == 0);
    CHECK(out.t_ms == 6);  /* 0..5 were overwritten; 6 is the oldest left */
    CHECK(ring_read(q, &cur, &out) == 0 && out.t_ms == 7);
    free(q);
}

TEST(ring_attach_keeps_a_live_ring) {
    /* a restarted guard must not wipe the ring under running readers */
    void *mem = malloc(ring_bytes(8));
    ring *q = ring_attach(mem, 8);
    for (uint64_t i = 0; i < 5; i++) { struct reading r = nth(i); ring_push(q, &r); }
    ring *again = ring_attach(mem, 8);
    CHECK(again == q && atomic_load(&again->head) == 5);
    free(mem);
}

TEST(ring_reader_not_ready_until_initialised) {
    void *mem = calloc(1, ring_bytes(8));  /* mapped before the guard set it up */
    CHECK(!ring_ready(mem));
    ring_attach(mem, 8);
    CHECK(ring_ready(mem));
    free(mem);
}

TEST(ring_saved_cursor_resume_counts_the_gap) {
    /* the recorder saves its position; restarted after a long outage it
     * resumes there, and what was overwritten meanwhile counts as dropped */
    ring *q = make(4);
    uint64_t cur = 0;
    struct reading out;
    for (uint64_t i = 0; i < 2; i++) { struct reading r = nth(i); ring_push(q, &r); }
    while (ring_read(q, &cur, &out) == 0) {}
    ring_save_cursor(q, cur);                       /* stored 0..1, then died */
    for (uint64_t i = 2; i < 12; i++) { struct reading r = nth(i); ring_push(q, &r); }
    uint64_t resumed = ring_saved_cursor(q);        /* a new recorder */
    CHECK(resumed == 2);
    CHECK(ring_read(q, &resumed, &out) == 0 && out.t_ms == 8);
    CHECK(ring_drops(q) == 6);                      /* 2..7 were lost, and counted */
    free(q);
}
