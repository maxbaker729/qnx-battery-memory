/* Where the battery's lifelong history is kept. One interface, two
 * backends: DuckDB (the port) and SQLite (ships with QNX). Both run the
 * same SQL (src/core/cycles_sql.h). Table:
 *   readings(t_ms UBIGINT, cycle UINTEGER, phase UTINYINT,
 *            volts REAL, amps REAL, temp_c REAL)  */
#ifndef STORE_H
#define STORE_H

#include <stddef.h>
#include <stdint.h>

#include "cycles.h"
#include "reading.h"

typedef struct store store_t;

/* backend: "sqlite" or "duckdb". Returns NULL if the backend is not built
 * in or the file cannot be opened. */
store_t *store_open(const char *path, const char *backend);

/* Append rows in one transaction. Returns 0, or a negative errno-style
 * code (-EIO when the write fails); the store stays usable. */
int store_append(store_t *, const struct reading *rows, size_t n);

/* Per-cycle summaries from from_cycle on, as cycles_summarize() computes.
 * Returns 0, -ENOSPC if more than cap, or -EIO. */
int store_query_cycles(store_t *, uint32_t from_cycle, struct cycle_summary *out,
                       size_t cap, size_t *n_out);

/* Highest cycle stored, 0 if none. */
uint32_t store_max_cycle(store_t *);

/* Newest reading's t_ms, 0 if none: a restarted recorder skips anything
 * at or before it, so nothing is stored twice. */
uint64_t store_max_t_ms(store_t *);

/* Number of readings stored. */
uint64_t store_count(store_t *);

void store_close(store_t *);

/* What each backend provides (store.c dispatches). */
struct store_ops {
    void *(*open)(const char *path);
    int (*append)(void *, const struct reading *, size_t);
    int (*query_cycles)(void *, uint32_t, struct cycle_summary *, size_t, size_t *);
    uint32_t (*max_cycle)(void *);
    uint64_t (*max_t_ms)(void *);
    uint64_t (*count)(void *);
    void (*close)(void *);
};

extern const struct store_ops store_sqlite_ops;
extern const struct store_ops store_duckdb_ops;  /* only when built with HAVE_DUCKDB */

#define STORE_SCHEMA \
    "CREATE TABLE IF NOT EXISTS readings(t_ms UBIGINT, cycle UINTEGER, phase UTINYINT," \
    " volts REAL, amps REAL, temp_c REAL)"

#endif
