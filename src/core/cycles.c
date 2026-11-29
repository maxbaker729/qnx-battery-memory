#include "cycles.h"

#include <errno.h>
#include <math.h>

/* Discharge current as a positive number; 0 while charging or resting. */
static double drawn(float amps) { return amps < 0 ? -amps : 0.0; }

/* Running totals for the cycle being read. */
struct acc {
    double ah_ms;                    /* amp-milliseconds delivered */
    double temp_start, temp_max;     /* over discharge samples */
    double abs_amps_sum;
    size_t n_discharge;
    uint64_t charge_first, charge_last;
    int has_charge;
    uint64_t last_discharge_t;  /* for the hole check */
    int hole;
};

static struct cycle_summary finish(uint32_t cycle, const struct acc *a) {
    struct cycle_summary s = {0};
    s.cycle = cycle;
    s.capacity_ah = (float)(a->ah_ms / 3600000.0);
    if (a->n_discharge > 0) {
        double mean_amps = a->abs_amps_sum / (double)a->n_discharge;
        if (mean_amps > 0)
            s.temp_rise_per_amp = (float)((a->temp_max - a->temp_start) / mean_amps);
    }
    if (a->has_charge)
        s.charge_minutes = (float)((a->charge_last - a->charge_first) / 60000.0);
    s.complete = a->has_charge && a->n_discharge > 0 && !a->hole;
    return s;
}

static void add(struct acc *a, const struct reading *prev, const struct reading *r) {
    if (prev && r->t_ms - prev->t_ms <= CYCLE_MAX_GAP_MS)  /* trapezoid rule */
        a->ah_ms += 0.5 * (drawn(r->amps) + drawn(prev->amps)) * (double)(r->t_ms - prev->t_ms);

    if (r->phase == PHASE_DISCHARGE) {
        /* Readings missing mid-discharge would make capacity and heat read
         * low. (Charge time is first-to-last, so gaps while charging, which
         * NASA's own log has, do not matter.) */
        if (a->n_discharge > 0 && r->t_ms - a->last_discharge_t > CYCLE_MAX_GAP_MS) a->hole = 1;
        a->last_discharge_t = r->t_ms;
        if (a->n_discharge == 0) a->temp_start = a->temp_max = r->temp_c;
        a->temp_max = fmax(a->temp_max, r->temp_c);
        a->abs_amps_sum += fabs(r->amps);
        a->n_discharge++;
    } else if (r->phase == PHASE_CHARGE) {
        if (!a->has_charge) a->charge_first = r->t_ms;
        a->charge_last = r->t_ms;
        a->has_charge = 1;
    }
}

int cycles_summarize(const struct reading *r, size_t n,
                     struct cycle_summary *out, size_t cap, size_t *n_out) {
    *n_out = 0;
    struct acc a = {0};
    for (size_t i = 0; i < n; i++) {
        int new_cycle = i > 0 && r[i].cycle != r[i - 1].cycle;
        if (new_cycle) {
            if (*n_out == cap) return -ENOSPC;
            out[(*n_out)++] = finish(r[i - 1].cycle, &a);
            a = (struct acc){0};
        }
        add(&a, (i > 0 && !new_cycle) ? &r[i - 1] : NULL, &r[i]);
    }
    if (n > 0) {
        if (*n_out == cap) return -ENOSPC;
        out[(*n_out)++] = finish(r[n - 1].cycle, &a);
    }
    return 0;
}
