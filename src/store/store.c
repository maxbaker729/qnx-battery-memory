#include "store.h"

#include <stdlib.h>
#include <string.h>

struct store {
    const struct store_ops *ops;
    void *impl;
};

store_t *store_open(const char *path, const char *backend) {
    const struct store_ops *ops = NULL;
    if (strcmp(backend, "sqlite") == 0) ops = &store_sqlite_ops;
#ifdef HAVE_DUCKDB
    if (strcmp(backend, "duckdb") == 0) ops = &store_duckdb_ops;
#endif
    if (!ops) return NULL;
    void *impl = ops->open(path);
    if (!impl) return NULL;
    store_t *s = malloc(sizeof *s);
    if (!s) { ops->close(impl); return NULL; }
    *s = (store_t){ops, impl};
    return s;
}

int store_append(store_t *s, const struct reading *rows, size_t n) {
    return s->ops->append(s->impl, rows, n);
}

int store_query_cycles(store_t *s, uint32_t from, struct cycle_summary *out, size_t cap, size_t *n_out) {
    return s->ops->query_cycles(s->impl, from, out, cap, n_out);
}

uint32_t store_max_cycle(store_t *s) { return s->ops->max_cycle(s->impl); }
uint64_t store_max_t_ms(store_t *s) { return s->ops->max_t_ms(s->impl); }
uint64_t store_count(store_t *s) { return s->ops->count(s->impl); }

void store_close(store_t *s) {
    if (!s) return;
    s->ops->close(s->impl);
    free(s);
}
