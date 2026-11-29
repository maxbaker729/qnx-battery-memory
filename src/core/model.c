#include "model.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { M_TEMP_RISE = 0, M_CHARGE_MIN = 1 };

struct model_cfg model_cfg_default(void) {
    return (struct model_cfg){
        .baseline_cycles = 20,
        .ewma_alpha = 0.2f,
        .drift_sigma = 3.0f,
        .drift_consecutive = 3,
        .fit_window = 30,
        .eol_fraction = 0.80f,
        .cycles_per_month = 25.0f,
    };
}

void model_init(struct model_state *m, const struct model_cfg *cfg) {
    memset(m, 0, sizeof *m);
    m->cfg = *cfg;
    if (m->cfg.fit_window > MODEL_FIT_MAX) m->cfg.fit_window = MODEL_FIT_MAX;
    m->last.status = MODEL_LEARNING;
    m->last.health_pct = m->last.months_to_eol = -1;
}

/* Welford's running mean and variance. */
static void welford(double x, uint32_t n, double *mean, double *m2) {
    double d = x - *mean;
    *mean += d / n;
    *m2 += d * (x - *mean);
}

/* A near-constant baseline would make any wobble look like drift, so the
 * spread is never taken as less than 1% of the mean. */
static double spread(double m2, uint32_t n, double mean) {
    double sd = n > 1 ? sqrt(m2 / (n - 1)) : 0;
    return fmax(sd, fmax(0.01 * fabs(mean), 1e-3));
}

/* Least-squares line through the recent (cycle, capacity) points, solved
 * for the cycle where capacity reaches eol_fraction of the baseline. */
static float months_to_eol(const struct model_state *m, uint32_t now) {
    uint32_t n = m->fit_n;
    if (n < 2) return -1;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (uint32_t i = 0; i < n; i++) {
        double x = m->fit_cycle[i], y = m->fit_cap[i];
        sx += x; sy += y; sxx += x * x; sxy += x * y;
    }
    double denom = n * sxx - sx * sx;
    if (denom == 0) return -1;
    double slope = (n * sxy - sx * sy) / denom;
    if (slope >= 0) return -1;  /* not degrading */
    double intercept = (sy - slope * sx) / n;
    double eol_cycle = (m->cfg.eol_fraction * m->cap_mean - intercept) / slope;
    double left = fmax(eol_cycle - now, 0);
    return (float)(left / m->cfg.cycles_per_month);
}

static void describe(char *out, size_t len, int metric, double diff) {
    if (metric == M_TEMP_RISE)
        snprintf(out, len, "running %.1f \xC2\xB0""C per amp %s than its own normal",
                 fabs(diff), diff > 0 ? "hotter" : "cooler");
    else
        snprintf(out, len, "charging %.0f min %s than its own normal",
                 fabs(diff), diff > 0 ? "longer" : "shorter");
}

struct model_out model_update(struct model_state *m, const struct cycle_summary *c) {
    double x[MODEL_METRICS] = {c->temp_rise_per_amp, c->charge_minutes};
    if (!c->complete || !isfinite(c->capacity_ah) || !isfinite(x[0]) || !isfinite(x[1]))
        return m->last;

    m->seen++;
    m->last_cap = c->capacity_ah;
    uint32_t w = m->cfg.fit_window;
    m->fit_cycle[m->fit_next] = c->cycle;
    m->fit_cap[m->fit_next] = c->capacity_ah;
    m->fit_next = (m->fit_next + 1) % w;
    if (m->fit_n < w) m->fit_n++;

    struct model_out o = {.cycles_seen = m->seen, .health_pct = -1, .months_to_eol = -1};

    if (m->seen <= m->cfg.baseline_cycles) {
        for (int k = 0; k < MODEL_METRICS; k++) welford(x[k], m->seen, &m->mean[k], &m->m2[k]);
        welford(c->capacity_ah, m->seen, &m->cap_mean, &m->cap_m2);
        if (m->seen < m->cfg.baseline_cycles) {
            o.status = MODEL_LEARNING;
            return m->last = o;
        }
        for (int k = 0; k < MODEL_METRICS; k++) {
            m->sd[k] = spread(m->m2[k], m->seen, m->mean[k]);
            m->ewma[k] = m->mean[k];
        }
    } else {
        for (int k = 0; k < MODEL_METRICS; k++) {
            m->ewma[k] = m->cfg.ewma_alpha * x[k] + (1 - m->cfg.ewma_alpha) * m->ewma[k];
            int outside = fabs(m->ewma[k] - m->mean[k]) > m->cfg.drift_sigma * m->sd[k];
            m->out_count[k] = outside ? m->out_count[k] + 1 : 0;
        }
    }

    o.status = MODEL_OK;
    for (int k = 0; k < MODEL_METRICS; k++) {
        if (m->out_count[k] >= m->cfg.drift_consecutive) {
            o.status = MODEL_DRIFT;
            describe(o.reason, sizeof o.reason, k, m->ewma[k] - m->mean[k]);
            break;
        }
    }
    o.health_pct = (float)(100.0 * m->last_cap / m->cap_mean);
    o.months_to_eol = months_to_eol(m, c->cycle);
    return m->last = o;
}
