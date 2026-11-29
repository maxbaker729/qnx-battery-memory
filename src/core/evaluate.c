#include "evaluate.h"

struct eval_cfg eval_cfg_default(void) {
    return (struct eval_cfg){.rated_ah = 2.0f, .fixed_fraction = 0.80f, .eol_ah = 1.4f, .eol_confirm = 3};
}

static const uint32_t history_marks[EVAL_HISTORIES] = {20, 50, 100};

struct eval_result evaluate_cell(const struct cycle_summary *c, size_t n,
                                 const struct model_cfg *mc, const struct eval_cfg *ec) {
    struct eval_result r = {.eol_cycle = EVAL_NEVER, .learned_cycle = EVAL_NEVER, .fixed_cycle = EVAL_NEVER};
    struct model_state m;
    model_init(&m, mc);
    uint32_t below = 0;
    int drifting = 0;
    uint32_t drift_started_at = 0;  /* complete cycles seen when the episode began */

    for (size_t i = 0; i < n; i++) {
        if (!c[i].complete) continue;
        r.cycles++;
        int32_t cyc = (int32_t)c[i].cycle;

        if (r.fixed_cycle == EVAL_NEVER && c[i].capacity_ah < ec->fixed_fraction * ec->rated_ah)
            r.fixed_cycle = cyc;
        below = c[i].capacity_ah < ec->eol_ah ? below + 1 : 0;
        if (r.eol_cycle == EVAL_NEVER && below == ec->eol_confirm)
            r.eol_cycle = (int32_t)c[i].cycle - (int32_t)(ec->eol_confirm - 1);

        struct model_out o = model_update(&m, &c[i]);
        int now = o.status == MODEL_DRIFT;
        if (now && !drifting) {
            drift_started_at = r.cycles;
            if (r.learned_cycle == EVAL_NEVER) r.learned_cycle = cyc;
        }
        if (!now && drifting)  /* a warning withdrawn */
            for (int h = 0; h < EVAL_HISTORIES; h++)
                if (drift_started_at > history_marks[h]) r.retracted[h]++;
        drifting = now;
    }
    return r;
}
