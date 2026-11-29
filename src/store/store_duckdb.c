/* The DuckDB backend (the port in ../duckdb-qnx). Built only with
 * HAVE_DUCKDB. DuckDB allows one read-write process per database file. */
#ifdef HAVE_DUCKDB
#include "duckdb.h"  /* first: on QNX it must precede system headers */

#include <errno.h>
#include <stdlib.h>

#include "cycles_sql.h"
#include "store.h"

struct dk {
    duckdb_database db;
    duckdb_connection con;
    duckdb_prepared_statement cycles;
};

static void dk_close(void *p) {
    struct dk *s = p;
    if (!s) return;
    duckdb_destroy_prepare(&s->cycles);
    duckdb_disconnect(&s->con);
    duckdb_close(&s->db);
    free(s);
}

static void *dk_open(const char *path) {
    struct dk *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (duckdb_open(path, &s->db) != DuckDBSuccess || duckdb_connect(s->db, &s->con) != DuckDBSuccess ||
        duckdb_query(s->con, STORE_SCHEMA, NULL) != DuckDBSuccess ||
        duckdb_prepare(s->con, CYCLES_SQL, &s->cycles) != DuckDBSuccess) {
        dk_close(s);
        return NULL;
    }
    return s;
}

static int dk_append(void *p, const struct reading *r, size_t n) {
    struct dk *s = p;
    duckdb_appender app;
    if (duckdb_appender_create(s->con, NULL, "readings", &app) != DuckDBSuccess) return -EIO;
    int ok = 1;
    for (size_t i = 0; i < n && ok; i++) {
        ok = duckdb_append_uint64(app, r[i].t_ms) == DuckDBSuccess &&
             duckdb_append_uint32(app, r[i].cycle) == DuckDBSuccess &&
             duckdb_append_uint8(app, r[i].phase) == DuckDBSuccess &&
             duckdb_append_float(app, r[i].volts) == DuckDBSuccess &&
             duckdb_append_float(app, r[i].amps) == DuckDBSuccess &&
             duckdb_append_float(app, r[i].temp_c) == DuckDBSuccess &&
             duckdb_appender_end_row(app) == DuckDBSuccess;
    }
    ok = ok && duckdb_appender_close(app) == DuckDBSuccess;
    duckdb_appender_destroy(&app);
    return ok ? 0 : -EIO;
}

static int dk_query_cycles(void *p, uint32_t from, struct cycle_summary *out, size_t cap, size_t *n_out) {
    struct dk *s = p;
    duckdb_result res;
    *n_out = 0;
    duckdb_clear_bindings(s->cycles);
    if (duckdb_bind_uint32(s->cycles, 1, from) != DuckDBSuccess ||
        duckdb_execute_prepared(s->cycles, &res) != DuckDBSuccess) {
        duckdb_destroy_result(&res);
        return -EIO;
    }
    int rc = 0;
    idx_t rows = duckdb_row_count(&res);
    for (idx_t i = 0; i < rows; i++) {
        if (*n_out == cap) { rc = -ENOSPC; break; }
        out[(*n_out)++] = (struct cycle_summary){
            .cycle = duckdb_value_uint32(&res, 0, i),
            .capacity_ah = (float)duckdb_value_double(&res, 1, i),
            .temp_rise_per_amp = (float)duckdb_value_double(&res, 2, i),
            .charge_minutes = (float)duckdb_value_double(&res, 3, i),
            .complete = (uint8_t)duckdb_value_int32(&res, 4, i),
        };
    }
    duckdb_destroy_result(&res);
    return rc;
}

static uint64_t scalar(struct dk *s, const char *sql) {
    duckdb_result res;
    uint64_t v = 0;
    if (duckdb_query(s->con, sql, &res) == DuckDBSuccess && duckdb_row_count(&res) > 0)
        v = duckdb_value_uint64(&res, 0, 0);
    duckdb_destroy_result(&res);
    return v;
}

static uint32_t dk_max_cycle(void *p) { return (uint32_t)scalar(p, "SELECT COALESCE(MAX(cycle), 0) FROM readings"); }
static uint64_t dk_max_t_ms(void *p) { return scalar(p, "SELECT COALESCE(MAX(t_ms), 0) FROM readings"); }
static uint64_t dk_count(void *p) { return scalar(p, "SELECT COUNT(*) FROM readings"); }

const struct store_ops store_duckdb_ops = {
    .open = dk_open,
    .append = dk_append,
    .query_cycles = dk_query_cycles,
    .max_cycle = dk_max_cycle,
    .max_t_ms = dk_max_t_ms,
    .count = dk_count,
    .close = dk_close,
};
#else
typedef int store_duckdb_not_built;  /* ISO C wants a non-empty file */
#endif
