#include <errno.h>
#include <sqlite3.h>
#include <string.h>

#include "cycles.h"
#include "cycles_sql.h"
#include "test.h"

#define MAXR 4096
static struct reading rows[MAXR];
static size_t nrows;

static void add(uint64_t t_ms, uint32_t cycle, uint8_t phase, float amps, float temp) {
    rows[nrows++] = (struct reading){t_ms, cycle, phase, 3.7f, amps, temp};
}

/* a charge (10 min at 1.5 A), then a discharge at `amps` for `secs` */
static void add_cycle(uint32_t cycle, uint64_t start, float amps, int secs, float t0, float t_max) {
    for (int s = 0; s <= 600; s += 10) add(start + s * 1000ull, cycle, PHASE_CHARGE, 1.5f, t0);
    start += 3600 * 1000ull;  /* an hour's rest, not recorded */
    for (int s = 0; s <= secs; s += 10) {
        float temp = t0 + (t_max - t0) * s / secs;
        add(start + s * 1000ull, cycle, PHASE_DISCHARGE, amps, temp);
    }
}

TEST(cycle_capacity_constant_current) {
    nrows = 0;
    add_cycle(1, 0, -1.5f, 7200, 24, 30);  /* 1.5 A for 2 h */
    struct cycle_summary s[4];
    size_t n = 0;
    CHECK(cycles_summarize(rows, nrows, s, 4, &n) == 0);
    CHECK(n == 1);
    CHECK_NEAR(s[0].capacity_ah, 3.0, 0.01);
    CHECK_NEAR(s[0].charge_minutes, 10.0, 1e-6);
    CHECK(s[0].complete == 1);
}

TEST(cycle_temp_rise_per_amp) {
    nrows = 0;
    add_cycle(1, 0, -2.0f, 3600, 25, 35);
    add(3 * 3600 * 1000ull, 1, PHASE_DISCHARGE, -2.0f, 33);  /* cools after the peak */
    struct cycle_summary s[1];
    size_t n = 0;
    cycles_summarize(rows, nrows, s, 1, &n);
    CHECK_NEAR(s[0].temp_rise_per_amp, 5.0, 1e-4);  /* (35 - 25) / 2 A */
}

TEST(cycle_incomplete_skipped) {
    nrows = 0;
    add(0, 1, PHASE_DISCHARGE, -2.0f, 25);  /* a discharge with no charge */
    add(10000, 1, PHASE_DISCHARGE, -2.0f, 25);
    add_cycle(2, 20000, -2.0f, 600, 25, 26);
    struct cycle_summary s[2];
    size_t n = 0;
    cycles_summarize(rows, nrows, s, 2, &n);
    CHECK(n == 2);
    CHECK(s[0].cycle == 1 && s[0].complete == 0);
    CHECK(s[1].cycle == 2 && s[1].complete == 1);
}

TEST(cycle_gap_not_integrated) {
    nrows = 0;
    add(0, 1, PHASE_DISCHARGE, -2.0f, 25);
    add(2 * 3600 * 1000ull, 1, PHASE_DISCHARGE, -2.0f, 25);  /* 2 h later */
    struct cycle_summary s[1];
    size_t n = 0;
    cycles_summarize(rows, nrows, s, 1, &n);
    CHECK_NEAR(s[0].capacity_ah, 0.0, 1e-9);
}

TEST(cycle_too_many_for_cap) {
    nrows = 0;
    add_cycle(1, 0, -2.0f, 60, 25, 26);
    add_cycle(2, 10 * 3600 * 1000ull, -2.0f, 60, 25, 26);
    struct cycle_summary s[1];
    size_t n = 0;
    CHECK(cycles_summarize(rows, nrows, s, 1, &n) == -ENOSPC);
    CHECK(n == 1 && s[0].cycle == 1);
}

TEST(cycle_matches_sql) {
    nrows = 0;
    add(0, 0, PHASE_DISCHARGE, -2.0f, 24);  /* cycle 0: no charge */
    add_cycle(1, 3600000ull, -2.0f, 3000, 24, 31);
    add_cycle(2, 20 * 3600000ull, -1.0f, 5000, 23, 27);
    add_cycle(3, 40 * 3600000ull, -4.0f, 1200, 25, 40);
    add_cycle(4, 60 * 3600000ull, -2.0f, 600, 25, 30);
    add(nrows ? rows[nrows - 1].t_ms + 7200000ull : 0, 4, PHASE_DISCHARGE, -2.0f, 30);  /* a hole */
    struct cycle_summary c[8];
    size_t n = 0;
    cycles_summarize(rows, nrows, c, 8, &n);

    sqlite3 *db;
    sqlite3_open(":memory:", &db);
    sqlite3_exec(db, "CREATE TABLE readings(t_ms INTEGER, cycle INTEGER, phase INTEGER,"
                     " volts REAL, amps REAL, temp_c REAL)", 0, 0, 0);
    sqlite3_stmt *ins;
    sqlite3_prepare_v2(db, "INSERT INTO readings VALUES(?,?,?,?,?,?)", -1, &ins, 0);
    for (size_t i = 0; i < nrows; i++) {
        sqlite3_bind_int64(ins, 1, (sqlite3_int64)rows[i].t_ms);
        sqlite3_bind_int(ins, 2, (int)rows[i].cycle);
        sqlite3_bind_int(ins, 3, rows[i].phase);
        sqlite3_bind_double(ins, 4, rows[i].volts);
        sqlite3_bind_double(ins, 5, rows[i].amps);
        sqlite3_bind_double(ins, 6, rows[i].temp_c);
        sqlite3_step(ins);
        sqlite3_reset(ins);
    }
    sqlite3_finalize(ins);

    sqlite3_stmt *q;
    CHECK(sqlite3_prepare_v2(db, CYCLES_SQL, -1, &q, 0) == SQLITE_OK);
    sqlite3_bind_int(q, 1, 0);
    size_t i = 0;
    while (sqlite3_step(q) == SQLITE_ROW && i < n) {
        CHECK(sqlite3_column_int(q, 0) == (int)c[i].cycle);
        CHECK_NEAR(sqlite3_column_double(q, 1), c[i].capacity_ah, 1e-3);
        CHECK_NEAR(sqlite3_column_double(q, 2), c[i].temp_rise_per_amp, 1e-3);
        CHECK_NEAR(sqlite3_column_double(q, 3), c[i].charge_minutes, 1e-3);
        CHECK(sqlite3_column_int(q, 4) == c[i].complete);
        i++;
    }
    CHECK(i == n && n == 5);
    CHECK(c[4].complete == 0);
    sqlite3_finalize(q);
    sqlite3_close(db);
}

TEST(cycle_with_a_hole_is_incomplete) {
    /* readings lost mid-discharge (ring drops) leave a hole: the capacity
     * would read low, so the cycle must not count as complete */
    nrows = 0;
    add_cycle(1, 0, -2.0f, 3600, 25, 30);
    for (size_t i = 0; i < nrows; i++)  /* cut 20 minutes out of the discharge */
        if (rows[i].phase == PHASE_DISCHARGE && rows[i].t_ms > 3600000ull + 600000 &&
            rows[i].t_ms < 3600000ull + 1800000)
            rows[i].cycle = 99;
    size_t k = 0;
    for (size_t i = 0; i < nrows; i++) if (rows[i].cycle != 99) rows[k++] = rows[i];
    nrows = k;
    struct cycle_summary s[2];
    size_t n = 0;
    cycles_summarize(rows, nrows, s, 2, &n);
    CHECK(n == 1 && s[0].complete == 0);
}
