/* The shared status block in /dev/shmem/battery.state. The guard writes
 * its part, the learner writes its part; dashd and bmstat copy them. Each
 * part has its own sequence counter (a seqlock): a writer never waits for a
 * reader, and a reader retries if it caught a write half-way. */
#ifndef BM_STATE_H
#define BM_STATE_H

#include <stdatomic.h>
#include <stdint.h>

#include "guard_logic.h"
#include "model.h"
#include "reading.h"

#define STATE_HIST 512

struct guard_part {
    struct reading latest;
    struct latency_stats lat;
    uint64_t ring_drops;
    uint64_t alerts;        /* readings that broke a limit */
    uint32_t last_alert;    /* enum guard_action of the latest alert */
    int32_t prio;           /* the guard's priority in this run */
};

struct learner_part {
    struct model_out model;
    uint32_t hist_n;                 /* entries in the history below */
    uint32_t hist_cycle[STATE_HIST];
    float hist_capacity[STATE_HIST];
    uint32_t query_ms;               /* how long the last analysis round took */
    uint64_t rounds;
};

struct battery_state {
    _Atomic uint32_t g_seq;
    struct guard_part g;
    _Atomic uint32_t l_seq;
    struct learner_part l;
};

struct battery_state *state_map(int create);
void seq_begin(_Atomic uint32_t *seq);
void seq_end(_Atomic uint32_t *seq);
void state_read_guard(struct battery_state *, struct guard_part *out);
void state_read_learner(struct battery_state *, struct learner_part *out);

#endif
