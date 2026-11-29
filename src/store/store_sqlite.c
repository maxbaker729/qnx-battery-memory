#include <errno.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>

#include "cycles_sql.h"
#include "store.h"

struct sq {
    sqlite3 *db;
    sqlite3_stmt *insert;
};

static void sq_close(void *p) {
    struct sq *s = p;
    if (!s) return;
    sqlite3_finalize(s->insert);
    sqlite3_close(s->db);
    free(s);
}

/* Create the table and the insert statement. If another process held the
 * lock when the store opened, this is retried at the next append rather
 * than leaving the store unable to write for good. */
static int ready(struct sq *s) {
    if (s->insert) return 1;
    sqlite3_exec(s->db, STORE_SCHEMA, 0, 0, 0);
    sqlite3_prepare_v2(s->db, "INSERT INTO readings VALUES(?,?,?,?,?,?)", -1, &s->insert, 0);
    return s->insert != NULL;
}

static void *sq_open(const char *path) {
    struct sq *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (sqlite3_open_v2(path, &s->db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL) != SQLITE_OK) {
        sq_close(s);
        return NULL;
    }
    /* Another process (recorder or learner) may hold the lock for a moment. */
    sqlite3_busy_timeout(s->db, 1000);
    /* WAL lets the learner read while the recorder writes. On a read-only
     * file this fails; the store still answers reads and appends return -EIO. */
    sqlite3_exec(s->db, "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL", 0, 0, 0);
    ready(s);
    return s;
}

static int sq_append(void *p, const struct reading *r, size_t n) {
    struct sq *s = p;
    if (!ready(s) || sqlite3_exec(s->db, "BEGIN", 0, 0, 0) != SQLITE_OK) return -EIO;
    for (size_t i = 0; i < n; i++) {
        sqlite3_bind_int64(s->insert, 1, (sqlite3_int64)r[i].t_ms);
        sqlite3_bind_int64(s->insert, 2, r[i].cycle);
        sqlite3_bind_int(s->insert, 3, r[i].phase);
        sqlite3_bind_double(s->insert, 4, r[i].volts);
        sqlite3_bind_double(s->insert, 5, r[i].amps);
        sqlite3_bind_double(s->insert, 6, r[i].temp_c);
        int rc = sqlite3_step(s->insert);
        sqlite3_reset(s->insert);
        if (rc != SQLITE_DONE) {
            sqlite3_exec(s->db, "ROLLBACK", 0, 0, 0);
            return -EIO;
        }
    }
    if (sqlite3_exec(s->db, "COMMIT", 0, 0, 0) != SQLITE_OK) {
        sqlite3_exec(s->db, "ROLLBACK", 0, 0, 0);
        return -EIO;
    }
    return 0;
}

static int sq_query_cycles(void *p, uint32_t from, struct cycle_summary *out, size_t cap, size_t *n_out) {
    struct sq *s = p;
    sqlite3_stmt *q;
    *n_out = 0;
    if (sqlite3_prepare_v2(s->db, CYCLES_SQL, -1, &q, 0) != SQLITE_OK) return -EIO;
    sqlite3_bind_int64(q, 1, from);
    int rc, result = 0;
    while ((rc = sqlite3_step(q)) == SQLITE_ROW) {
        if (*n_out == cap) { result = -ENOSPC; break; }
        out[(*n_out)++] = (struct cycle_summary){
            .cycle = (uint32_t)sqlite3_column_int64(q, 0),
            .capacity_ah = (float)sqlite3_column_double(q, 1),
            .temp_rise_per_amp = (float)sqlite3_column_double(q, 2),
            .charge_minutes = (float)sqlite3_column_double(q, 3),
            .complete = (uint8_t)sqlite3_column_int(q, 4),
        };
    }
    if (rc != SQLITE_ROW && rc != SQLITE_DONE) result = -EIO;
    sqlite3_finalize(q);
    return result;
}

/* One number from a one-row query; 0 on any error (or an empty table). */
static uint64_t scalar(struct sq *s, const char *sql) {
    sqlite3_stmt *q;
    uint64_t v = 0;
    if (sqlite3_prepare_v2(s->db, sql, -1, &q, 0) == SQLITE_OK) {
        if (sqlite3_step(q) == SQLITE_ROW) v = (uint64_t)sqlite3_column_int64(q, 0);
        sqlite3_finalize(q);
    }
    return v;
}

static uint32_t sq_max_cycle(void *p) { return (uint32_t)scalar(p, "SELECT COALESCE(MAX(cycle), 0) FROM readings"); }
static uint64_t sq_max_t_ms(void *p) { return scalar(p, "SELECT COALESCE(MAX(t_ms), 0) FROM readings"); }
static uint64_t sq_count(void *p) { return scalar(p, "SELECT COUNT(*) FROM readings"); }

const struct store_ops store_sqlite_ops = {
    .open = sq_open,
    .append = sq_append,
    .query_cycles = sq_query_cycles,
    .max_cycle = sq_max_cycle,
    .max_t_ms = sq_max_t_ms,
    .count = sq_count,
    .close = sq_close,
};
