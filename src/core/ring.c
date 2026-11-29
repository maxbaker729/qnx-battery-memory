#include "ring.h"

#include <errno.h>
#include <string.h>

size_t ring_bytes(size_t cap) { return sizeof(ring) + cap * sizeof(struct ring_slot); }

ring *ring_init(void *mem, size_t cap) {
    memset(mem, 0, ring_bytes(cap));
    ring *q = mem;
    q->cap = cap;
    atomic_store_explicit(&q->magic, RING_MAGIC, memory_order_release);  /* last: readers see cap */
    return q;
}

int ring_ready(const void *mem) {
    const ring *q = mem;
    return atomic_load_explicit(&((ring *)q)->magic, memory_order_acquire) == RING_MAGIC && q->cap > 0;
}

ring *ring_attach(void *mem, size_t cap) {
    ring *q = mem;
    if (ring_ready(mem) && q->cap == cap) return q;
    return ring_init(mem, cap);
}

void ring_save_cursor(ring *q, uint64_t cursor) { atomic_store_explicit(&q->saved, cursor, memory_order_release); }

uint64_t ring_saved_cursor(ring *q) { return atomic_load_explicit(&q->saved, memory_order_acquire); }

/* One writer only (the guard). The slot's seq is cleared while it is being
 * written, so a reader never accepts a half-written entry. */
void ring_push(ring *q, const struct reading *r) {
    uint64_t i = atomic_load_explicit(&q->head, memory_order_relaxed);
    struct ring_slot *s = &q->slots[i % q->cap];
    atomic_store_explicit(&s->seq, 0, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
    s->r = *r;
    atomic_store_explicit(&s->seq, i + 1, memory_order_release);
    atomic_store_explicit(&q->head, i + 1, memory_order_release);
}

static void skip(ring *q, uint64_t *cursor) {
    atomic_fetch_add_explicit(&q->drops, 1, memory_order_relaxed);
    (*cursor)++;
}

int ring_read(ring *q, uint64_t *cursor, struct reading *out) {
    for (;;) {
        uint64_t head = atomic_load_explicit(&q->head, memory_order_acquire);
        if (*cursor >= head) return -EAGAIN;
        if (head - *cursor > q->cap) {  /* fell behind: these were overwritten */
            atomic_fetch_add_explicit(&q->drops, head - q->cap - *cursor, memory_order_relaxed);
            *cursor = head - q->cap;
        }
        struct ring_slot *s = &q->slots[*cursor % q->cap];
        uint64_t seq = atomic_load_explicit(&s->seq, memory_order_acquire);
        if (seq != *cursor + 1) { skip(q, cursor); continue; }  /* overwritten meanwhile */
        *out = s->r;
        atomic_thread_fence(memory_order_acquire);
        if (atomic_load_explicit(&s->seq, memory_order_relaxed) != seq) { skip(q, cursor); continue; }
        (*cursor)++;
        return 0;
    }
}

uint64_t ring_drops(ring *q) { return atomic_load_explicit(&q->drops, memory_order_relaxed); }
