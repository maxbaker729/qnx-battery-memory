/* The guard's checks: hard limits on every reading, and its own timing. */
#ifndef GUARD_LOGIC_H
#define GUARD_LOGIC_H

#include <stdint.h>

#include "reading.h"

struct limits {
    float v_max, v_min;  /* volts */
    float t_max_c;       /* cell temperature */
    float i_max_a;       /* |amps| */
};

/* Limits for the NASA cells (data/README.md, "Guard limits"). */
struct limits limits_default(void);

enum guard_action {
    GUARD_OK = 0,
    GUARD_ALERT_OVERVOLT,
    GUARD_ALERT_UNDERVOLT,
    GUARD_ALERT_OVERTEMP,
    GUARD_ALERT_OVERCURRENT,
    GUARD_ALERT_BAD_READING,  /* NaN or infinite: a sensor fault, never "OK" */
};

enum guard_action guard_check(const struct limits *, const struct reading *);
const char *guard_action_name(enum guard_action);

#define GUARD_DEADLINE_US 5000

struct latency_stats {
    uint64_t n, misses;
    uint32_t max_us;
    uint32_t hist[64];  /* bucket b counts reactions of 2^(b-1) to 2^b - 1 us */
};

void latency_add(struct latency_stats *, uint32_t us, uint32_t deadline_us);
/* Upper edge of the histogram bucket holding the 99th percentile; 0 if empty. */
uint32_t latency_p99_us(const struct latency_stats *);

#endif
