#include <errno.h>
#include <sqlite3.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "store.h"
#include "test.h"

static const char *backend(void) {
    const char *b = getenv("STORE_BACKEND");  /* QNX runs this with duckdb */
    return b ? b : "sqlite";
}

static void rm_db(const char *p) {
    char side[160];
    remove(p);
    snprintf(side, sizeof side, "%s-wal", p); remove(side);
    snprintf(side, sizeof side, "%s-shm", p); remove(side);
}

static void tmp_path(char *buf, size_t len, const char *name) {
    snprintf(buf, len, "/tmp/bm_test_%d_%s.db", (int)getpid(), name);
    rm_db(buf);
}

/* `secs` of discharge at `amps`, one sample a second, after a short charge */
static size_t make_cycle(struct reading *r, uint32_t cycle, uint64_t start, float amps, int secs) {
    size_t n = 0;
    for (int s = 0; s <= 60; s += 10) r[n++] = (struct reading){start + s * 1000ull, cycle, PHASE_CHARGE, 4.1f, 1.5f, 24};
    start += 3600000ull;
    for (int s = 0; s <= secs; s++) r[n++] = (struct reading){start + s * 1000ull, cycle, PHASE_DISCHARGE, 3.7f, amps, 25};
    return n;
}

static struct reading buf[8000];

TEST(store_append_and_max_cycle) {
    char p[128];
    tmp_path(p, sizeof p, "max");
    store_t *s = store_open(p, backend());
    CHECK(s != NULL);
    if (!s) return;
    CHECK(store_max_cycle(s) == 0);
    size_t n = make_cycle(buf, 1, 0, -2.0f, 60);
    n += make_cycle(buf + n, 2, 10 * 3600000ull, -2.0f, 60);
    CHECK(store_append(s, buf, n) == 0);
    CHECK(store_max_cycle(s) == 2);
    store_close(s);
    rm_db(p);
}

TEST(store_query_cycles_capacity) {
    char p[128];
    tmp_path(p, sizeof p, "cap");
    store_t *s = store_open(p, backend());
    if (!s) { CHECK(s != NULL); return; }
    size_t n = make_cycle(buf, 1, 0, -2.0f, 3600);  /* 2.0 A for 1 h */
    CHECK(store_append(s, buf, n) == 0);
    struct cycle_summary c[4];
    size_t got = 0;
    CHECK(store_query_cycles(s, 0, c, 4, &got) == 0);
    CHECK(got == 1);
    CHECK_NEAR(c[0].capacity_ah, 2.0, 0.01);
    CHECK(c[0].complete == 1);
    store_close(s);
    rm_db(p);
}

TEST(store_resume_max_cycle) {
    char p[128];
    tmp_path(p, sizeof p, "resume");
    store_t *s = store_open(p, backend());
    if (!s) { CHECK(s != NULL); return; }
    size_t n = make_cycle(buf, 1, 0, -2.0f, 60);
    store_append(s, buf, n);
    store_close(s);

    s = store_open(p, backend());  /* the recorder restarted */
    CHECK(store_max_cycle(s) == 1);
    n = make_cycle(buf, 2, 10 * 3600000ull, -2.0f, 60);
    CHECK(store_append(s, buf, n) == 0);
    CHECK(store_max_cycle(s) == 2);
    struct cycle_summary c[4];
    size_t got = 0;
    store_query_cycles(s, 2, c, 4, &got);
    CHECK(got == 1 && c[0].cycle == 2);  /* from_cycle honoured */
    store_close(s);
    rm_db(p);
}

TEST(store_append_to_unwritable_file_returns_error) {
    char p[128];
    tmp_path(p, sizeof p, "ro");
    store_t *s = store_open(p, backend());
    if (!s) { CHECK(s != NULL); return; }
    store_close(s);
    if (geteuid() == 0) { rm_db(p); return; }  /* root ignores file permissions */
    chmod(p, 0444);  /* the disk refuses writes from now on */
    s = store_open(p, backend());
    CHECK(s != NULL);  /* still opens, to answer reads */
    if (s) {
        size_t n = make_cycle(buf, 1, 0, -2.0f, 60);
        CHECK(store_append(s, buf, n) < 0);
        CHECK(store_max_cycle(s) == 0);  /* still answers reads */
        store_close(s);
    }
    chmod(p, 0644);
    rm_db(p);
}

TEST(store_unknown_backend_is_null) {
    char p[128];
    tmp_path(p, sizeof p, "none");
    CHECK(store_open(p, "postgres") == NULL);
}

TEST(store_open_while_another_process_holds_the_lock) {
    /* The recorder and the learner open the database at the same moment:
     * one must not end up unable to write for the rest of the run. */
    if (strcmp(backend(), "sqlite") != 0) return;
    char p[128];
    tmp_path(p, sizeof p, "locked");
    sqlite3 *other;
    sqlite3_open(p, &other);
    sqlite3_exec(other, "BEGIN EXCLUSIVE", 0, 0, 0);
    store_t *s = store_open(p, backend());  /* cannot create its table yet */
    sqlite3_exec(other, "COMMIT", 0, 0, 0);
    sqlite3_close(other);
    CHECK(s != NULL);
    if (!s) return;
    size_t n = make_cycle(buf, 1, 0, -2.0f, 60);
    CHECK(store_append(s, buf, n) == 0);
    CHECK(store_max_cycle(s) == 1);
    store_close(s);
    rm_db(p);
}

TEST(store_max_t_ms_and_count) {
    char p[128];
    tmp_path(p, sizeof p, "tcount");
    store_t *s = store_open(p, backend());
    if (!s) { CHECK(s != NULL); return; }
    CHECK(store_max_t_ms(s) == 0 && store_count(s) == 0);
    size_t n = make_cycle(buf, 1, 0, -2.0f, 60);
    store_append(s, buf, n);
    CHECK(store_count(s) == n);
    CHECK(store_max_t_ms(s) == buf[n - 1].t_ms);
    store_close(s);
    rm_db(p);
}
