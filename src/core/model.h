/* The learner: each battery's own normal, drift from it, and when it will
 * need service. Fed one cycle summary at a time. */
#ifndef MODEL_H
#define MODEL_H

#include <stdint.h>

#include "cycles.h"

struct model_cfg {
    uint32_t baseline_cycles;   /* complete cycles that define "normal" */
    float ewma_alpha;           /* smoothing of each watched metric */
    float drift_sigma;          /* how many std devs from normal is drift */
    uint32_t drift_consecutive; /* cycles in a row before it is reported */
    uint32_t fit_window;        /* recent cycles used for the projection */
    float eol_fraction;         /* end of life: this share of baseline capacity */
    float cycles_per_month;     /* assumption, labelled on screen */
};

struct model_cfg model_cfg_default(void);

enum model_status { MODEL_LEARNING, MODEL_OK, MODEL_DRIFT };

struct model_out {
    enum model_status status;
    float health_pct;     /* capacity now vs baseline; -1 while learning */
    float months_to_eol;  /* -1 while learning or when not degrading */
    uint32_t cycles_seen; /* complete cycles used */
    char reason[96];      /* what drifted, in words; empty otherwise */
};

/* Watched for drift: temperature rise per amp, and charge time. */
enum { MODEL_METRICS = 2, MODEL_FIT_MAX = 256 };

/* The fields are private; the struct is public so it can be allocated
 * statically (no malloc on the car). */
struct model_state {
    struct model_cfg cfg;
    uint32_t seen;
    double mean[MODEL_METRICS], m2[MODEL_METRICS], sd[MODEL_METRICS];
    double ewma[MODEL_METRICS];
    uint32_t out_count[MODEL_METRICS];
    double cap_mean, cap_m2, last_cap;
    uint32_t fit_cycle[MODEL_FIT_MAX];
    float fit_cap[MODEL_FIT_MAX];
    uint32_t fit_n, fit_next;
    struct model_out last;
};

void model_init(struct model_state *, const struct model_cfg *);

/* Incomplete or non-finite cycles are ignored: the previous output is
 * returned unchanged. */
struct model_out model_update(struct model_state *, const struct cycle_summary *c);

#endif
