/* Per-cycle battery metrics, computed from raw readings. */
#ifndef CYCLES_H
#define CYCLES_H

#include <stddef.h>
#include <stdint.h>

#include "reading.h"

/* Readings further apart than this are not integrated across: the gap is
 * a pause (a rest between operations, the off half of a pulsed load). */
#define CYCLE_MAX_GAP_MS 60000

struct cycle_summary {
    uint32_t cycle;
    float capacity_ah;        /* charge delivered while discharging */
    float temp_rise_per_amp;  /* (max - start temp) / mean |amps|, discharge only */
    float charge_minutes;     /* first to last charging sample */
    uint8_t complete;         /* 1 if it has a charge and a discharge, and no hole:
                                 no two discharge readings more than
                                 CYCLE_MAX_GAP_MS apart (readings were lost) */
};

/* Summarise readings (sorted by t_ms) into one summary per cycle, in order.
 * Returns 0, or -ENOSPC if there were more cycles than `cap` (the first
 * `cap` are written). *n_out is the number written. */
int cycles_summarize(const struct reading *r, size_t n,
                     struct cycle_summary *out, size_t cap, size_t *n_out);

#endif
