#include "evaluate.h"
#include "test.h"

static struct cycle_summary cells[200];

/* Capacity falls from 2.0 Ah by 1/300 Ah a cycle (below 1.6 Ah = 80% of
 * rated at cycle 121); heat per amp is flat until cycle 60, then rises. */
static size_t synthetic(void) {
    for (uint32_t i = 1; i <= 200; i++) {
        float wobble = (i % 3) * 0.05f - 0.05f;
        float rise = 7.0f + wobble + (i > 60 ? 0.2f * (float)(i - 60) : 0.0f);
        cells[i - 1] = (struct cycle_summary){i, 2.0f - (float)i / 300.0f, rise, 180, 1};
    }
    return 200;
}

TEST(evaluate_lead_time_synthetic) {
    size_t n = synthetic();
    struct model_cfg mc = model_cfg_default();
    struct eval_cfg ec = eval_cfg_default();
    struct eval_result r = evaluate_cell(cells, n, &mc, &ec);
    CHECK(r.cycles == 200);
    CHECK(r.learned_cycle != EVAL_NEVER && r.learned_cycle <= 75);
    CHECK(r.fixed_cycle == 121);
    CHECK(r.eol_cycle == 181);  /* 2.0 - 181/300 < 1.4 first at 181 */
}

TEST(evaluate_never_when_healthy) {
    for (uint32_t i = 1; i <= 60; i++) cells[i - 1] = (struct cycle_summary){i, 1.9f, 7.0f + (i % 2) * 0.05f, 180, 1};
    struct model_cfg mc = model_cfg_default();
    struct eval_cfg ec = eval_cfg_default();
    struct eval_result r = evaluate_cell(cells, 60, &mc, &ec);
    CHECK(r.learned_cycle == EVAL_NEVER && r.fixed_cycle == EVAL_NEVER && r.eol_cycle == EVAL_NEVER);
}

TEST(evaluate_counts_withdrawn_warnings) {
    /* a heat spike from cycle 60 to 70, then back to normal */
    for (uint32_t i = 1; i <= 120; i++) {
        float rise = 7.0f + (i % 2) * 0.05f + (i >= 60 && i < 70 ? 3.0f : 0.0f);
        cells[i - 1] = (struct cycle_summary){i, 1.9f, rise, 180, 1};
    }
    struct model_cfg mc = model_cfg_default();
    struct eval_cfg ec = eval_cfg_default();
    struct eval_result r = evaluate_cell(cells, 120, &mc, &ec);
    CHECK(r.learned_cycle >= 60 && r.learned_cycle <= 65);
    CHECK(r.retracted[0] == 1 && r.retracted[1] == 1 && r.retracted[2] == 0);
}

TEST(evaluate_skips_incomplete_cycles) {
    size_t n = synthetic();
    cells[10].complete = 0;
    cells[10].capacity_ah = 0.1f;  /* would look like end of life */
    struct model_cfg mc = model_cfg_default();
    struct eval_cfg ec = eval_cfg_default();
    struct eval_result r = evaluate_cell(cells, n, &mc, &ec);
    CHECK(r.cycles == 199);
    CHECK(r.fixed_cycle == 121);
}
