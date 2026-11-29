#include <string.h>

#include "model.h"
#include "test.h"

/* small deterministic noise in [-1, 1] */
static double noise(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return ((*s >> 8) / (double)(1u << 24)) * 2.0 - 1.0;
}

static struct cycle_summary cyc(uint32_t n, float cap, float rise, float chg) {
    return (struct cycle_summary){n, cap, rise, chg, 1};
}

static struct model_out upd(struct model_state *m, struct cycle_summary c) {
    return model_update(m, &c);
}

TEST(model_learning_until_baseline) {
    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    struct model_out o = {0};
    for (uint32_t i = 1; i <= 19; i++) o = model_update(&m, &(struct cycle_summary){i, 2.0f, 7.0f, 180, 1});
    CHECK(o.status == MODEL_LEARNING);
    CHECK(o.cycles_seen == 19);
    CHECK(o.health_pct == -1 && o.months_to_eol == -1);
}

TEST(model_ignores_incomplete_cycles) {
    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    upd(&m, cyc(1, 2.0f, 7.0f, 180));
    struct model_out o = model_update(&m, &(struct cycle_summary){2, 0.1f, 50.0f, 0, 0});
    CHECK(o.cycles_seen == 1);
}

TEST(model_ok_stable_cell) {
    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    uint32_t s = 1;
    struct model_out o = {0};
    for (uint32_t i = 1; i <= 80; i++)
        o = upd(&m, cyc(i, 2.0f + 0.01f * (float)noise(&s), 7.0f + 0.1f * (float)noise(&s),
                                  180 + 2 * (float)noise(&s)));
    CHECK(o.status == MODEL_OK);
    CHECK_NEAR(o.health_pct, 100.0, 1.5);
    CHECK(o.reason[0] == 0);
}

TEST(model_drift_on_temp_rise) {
    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    uint32_t s = 7;
    struct model_out o = {0};
    for (uint32_t i = 1; i <= 30; i++)
        o = upd(&m, cyc(i, 2.0f, 7.0f + 0.1f * (float)noise(&s), 180));
    CHECK(o.status == MODEL_OK);
    uint32_t flagged_at = 0;
    for (uint32_t i = 31; i <= 50; i++) {
        o = upd(&m, cyc(i, 2.0f, 10.0f + 0.1f * (float)noise(&s), 180));
        if (o.status == MODEL_DRIFT && !flagged_at) flagged_at = i;
    }
    CHECK(flagged_at >= 33 && flagged_at <= 40);  /* needs 3 in a row, not 1 */
    CHECK(strstr(o.reason, "hotter") != NULL);
}

TEST(model_projection_linear_fade) {
    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    struct model_out o = {0};
    double base = 0;
    for (uint32_t i = 1; i <= 100; i++) {
        float cap = 2.0f * (1.0f - 0.001f * (float)i);  /* 0.1% per cycle */
        if (i <= 20) base += cap / 20.0;
        o = upd(&m, cyc(i, cap, 7.0f, 180));
    }
    double true_cross = (1.0 - 0.8 * base / 2.0) / 0.001;  /* cap = 0.8 * baseline */
    double projected = 100 + o.months_to_eol * model_cfg_default().cycles_per_month;
    CHECK_NEAR(projected, true_cross, 5.0);
    CHECK(o.health_pct < 100);
}

TEST(model_no_degradation_returns_minus_one) {
    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    struct model_out o = {0};
    for (uint32_t i = 1; i <= 60; i++) o = upd(&m, cyc(i, 2.0f + 0.0005f * (float)i, 7.0f, 180));
    CHECK(o.status != MODEL_LEARNING);
    CHECK(o.months_to_eol == -1);
}

TEST(model_ignores_nan_cycle) {
    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    upd(&m, cyc(1, 2.0f, 7.0f, 180));
    struct model_out o = upd(&m, cyc(2, NAN, 7.0f, 180));
    CHECK(o.cycles_seen == 1);
}
