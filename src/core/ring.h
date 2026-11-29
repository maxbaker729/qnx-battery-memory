/* The shared ring between guard (one writer) and recorder/dashboard
 * (readers). Lives in caller-provided memory (QNX shared memory on the car).
 * The writer never blocks: when full it overwrites the oldest entry. A reader
 * that was overtaken counts what it missed as drops. Each slot carries a sequence number so a slow reader can
 * tell it was overtaken and skip to the oldest entry still valid. */
#ifndef RING_H
#define RING_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#include "reading.h"

struct ring_slot {
    _Atomic uint64_t seq;  /* 1 + index of the entry in this slot; 0 = empty */
    struct reading r;
};

typedef struct ring {
    uint64_t cap;
    _Atomic uint64_t head;   /* entries ever pushed */
    _Atomic uint64_t drops;  /* entries a reader missed because they were overwritten */
    struct ring_slot slots[];
} ring;

/* Bytes needed for a ring of `cap` entries. */
size_t ring_bytes(size_t cap);
ring *ring_init(void *mem, size_t cap);
void ring_push(ring *, const struct reading *);
/* Read the entry at *cursor and advance it. Returns 0, or -EAGAIN when
 * there is nothing new. A reader that fell behind is moved to the oldest
 * entry still in the ring. */
int ring_read(ring *, uint64_t *cursor, struct reading *out);
uint64_t ring_drops(ring *);

#endif
