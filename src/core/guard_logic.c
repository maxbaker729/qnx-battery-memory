#include "guard_logic.h"

#include <math.h>

struct limits limits_default(void) {
    /* NASA does not name the cell model, so these come from its test
     * protocol plus a margin, not a datasheet (data/README.md). */
    return (struct limits){.v_max = 4.4f, .v_min = 2.0f, .t_max_c = 60.0f, .i_max_a = 4.5f};
}

enum guard_action guard_check(const struct limits *l, const struct reading *r) {
    if (!isfinite(r->volts) || !isfinite(r->amps) || !isfinite(r->temp_c))
        return GUARD_ALERT_BAD_READING;
    if (r->volts > l->v_max) return GUARD_ALERT_OVERVOLT;
    if (r->volts < l->v_min) return GUARD_ALERT_UNDERVOLT;
    if (r->temp_c > l->t_max_c) return GUARD_ALERT_OVERTEMP;
    if (fabsf(r->amps) > l->i_max_a) return GUARD_ALERT_OVERCURRENT;
    return GUARD_OK;
}

const char *guard_action_name(enum guard_action a) {
    switch (a) {
    case GUARD_OK: return "ok";
    case GUARD_ALERT_OVERVOLT: return "over-voltage";
    case GUARD_ALERT_UNDERVOLT: return "under-voltage";
    case GUARD_ALERT_OVERTEMP: return "over-temperature";
    case GUARD_ALERT_OVERCURRENT: return "over-current";
    case GUARD_ALERT_BAD_READING: return "bad reading";
    }
    return "?";
}

void latency_add(struct latency_stats *s, uint32_t us, uint32_t deadline_us) {
    s->n++;
    if (us > deadline_us) s->misses++;
    if (us > s->max_us) s->max_us = us;
    unsigned b = 0;  /* number of bits in us: 0 -> 0, 1 -> 1, 100 -> 7 */
    for (uint32_t v = us; v; v >>= 1) b++;
    s->hist[b < 64 ? b : 63]++;
}
