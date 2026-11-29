/* A sequence lock: one writer, any number of readers in other processes.
 * The writer never waits. The counter is odd while a write is in progress. */
#ifndef SEQLOCK_H
#define SEQLOCK_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

void seq_begin(_Atomic uint32_t *seq);
void seq_end(_Atomic uint32_t *seq);
/* A restarted writer calls this first: if its predecessor died half-way
 * through a write (counter odd), the counter is made even again. */
void seq_writer_recover(_Atomic uint32_t *seq);
/* Copy n bytes from src once no write is in progress. A reader that keeps
 * catching a write sleeps 1 ms between tries and gives up after max_tries
 * with -EAGAIN (it never spins: on one CPU that would starve the writer). */
int seq_read(_Atomic uint32_t *seq, void *dst, const void *src, size_t n, int max_tries);

#endif
