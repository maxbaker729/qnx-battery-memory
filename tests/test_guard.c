#include <math.h>

#include "guard_logic.h"
#include "test.h"

static struct reading at(float v, float a, float t) {
    return (struct reading){0, 1, PHASE_DISCHARGE, v, a, t};
}

TEST(guard_each_limit) {
    struct limits l = {4.3f, 2.0f, 60.0f, 4.5f};
    struct reading r;
    r = at(3.7f, -2.0f, 30); CHECK(guard_check(&l, &r) == GUARD_OK);
    r = at(4.35f, 1.5f, 30); CHECK(guard_check(&l, &r) == GUARD_ALERT_OVERVOLT);
    r = at(1.9f, -2.0f, 30); CHECK(guard_check(&l, &r) == GUARD_ALERT_UNDERVOLT);
    r = at(3.7f, -2.0f, 61); CHECK(guard_check(&l, &r) == GUARD_ALERT_OVERTEMP);
    r = at(3.7f, -4.6f, 30); CHECK(guard_check(&l, &r) == GUARD_ALERT_OVERCURRENT);
    r = at(3.7f, 4.6f, 30);  CHECK(guard_check(&l, &r) == GUARD_ALERT_OVERCURRENT);
}

TEST(guard_nan_reading_alerts) {
    struct limits l = limits_default();
    struct reading r = at(NAN, -2.0f, 30);
    CHECK(guard_check(&l, &r) == GUARD_ALERT_BAD_READING);
    r = at(3.7f, -2.0f, INFINITY);
    CHECK(guard_check(&l, &r) == GUARD_ALERT_BAD_READING);
}

TEST(guard_defaults_pass_clean_nasa_ranges) {
    /* B0005-B0018 after cleaning: 2.12-4.31 V, 22-42 C, up to 4.5 A on other groups */
    struct limits l = limits_default();
    struct reading r = at(4.31f, 1.53f, 42); CHECK(guard_check(&l, &r) == GUARD_OK);
    r = at(2.12f, -2.0f, 23); CHECK(guard_check(&l, &r) == GUARD_OK);
}

TEST(latency_miss_counted) {
    struct latency_stats s = {0};
    latency_add(&s, 100, GUARD_DEADLINE_US);
    latency_add(&s, 5000, GUARD_DEADLINE_US);  /* exactly on time */
    latency_add(&s, 7000, GUARD_DEADLINE_US);
    CHECK(s.n == 3);
    CHECK(s.misses == 1);
    CHECK(s.max_us == 7000);
    CHECK(s.hist[7] == 1);   /* 100 us: 64..127 */
    CHECK(s.hist[13] == 2);  /* 5000, 7000 us: 4096..8191 */
}

TEST(latency_p99_from_histogram) {
    struct latency_stats s = {0};
    for (int i = 0; i < 99; i++) latency_add(&s, 100, GUARD_DEADLINE_US);
    latency_add(&s, 7000, GUARD_DEADLINE_US);
    CHECK(latency_p99_us(&s) == 127);   /* 99 of 100 are in the 64..127 bucket */
    latency_add(&s, 7000, GUARD_DEADLINE_US);
    CHECK(latency_p99_us(&s) == 8191);  /* now only 98% are fast */
    struct latency_stats empty = {0};
    CHECK(latency_p99_us(&empty) == 0);
}
