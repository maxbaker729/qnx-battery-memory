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

#define RING_MAGIC 0x52494e4742415431ull  /* "RINGBAT1": set once initialised */

typedef struct ring {
    _Atomic uint64_t magic;
    uint64_t cap;
    _Atomic uint64_t head;   /* entries ever pushed */
    _Atomic uint64_t saved;  /* the main reader's saved position (the recorder) */
    _Atomic uint64_t drops;  /* entries a reader missed because they were overwritten */
    struct ring_slot slots[];
} ring;

/* Bytes needed for a ring of `cap` entries. */
size_t ring_bytes(size_t cap);
ring *ring_init(void *mem, size_t cap);
/* Use the ring already in `mem` if it is initialised for `cap`; otherwise
 * initialise it. A restarted writer must not wipe a ring readers are using. */
ring *ring_attach(void *mem, size_t cap);
/* 1 once the writer has initialised the ring in `mem` (readers wait for it). */
int ring_ready(const void *mem);
/* The main reader saves the position up to which it has stored everything;
 * restarted, it resumes there, and what was overwritten meanwhile counts as
 * dropped (ring_read's fell-behind path). */
void ring_save_cursor(ring *, uint64_t cursor);
uint64_t ring_saved_cursor(ring *);
void ring_push(ring *, const struct reading *);
/* Read the entry at *cursor and advance it. Returns 0, or -EAGAIN when
 * there is nothing new. A reader that fell behind is moved to the oldest
 * entry still in the ring. */
int ring_read(ring *, uint64_t *cursor, struct reading *out);
uint64_t ring_drops(ring *);

#endif
