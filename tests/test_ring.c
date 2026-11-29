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
