/* learner: low priority. Reads finished cycles from storage, updates the
 * battery's model (its own normal, drift, months to service) and publishes
 * the result for the driver screen.
 *   learner [--db F] [--backend sqlite|duckdb] [--interval-ms 1000]
 *           [--load normal|heavy]
 * --load heavy adds a full re-analysis of the whole history every round
 * (a window-function scan of every reading): the overload proof's load. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "common.h"
#include "model.h"
#include "state.h"
#include "store.h"

#define MAX_CYCLES 2048

static volatile sig_atomic_t stop;
static void on_term(int sig) { (void)sig; stop = 1; }

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static void remember(struct learner_part *l, const struct cycle_summary *c) {
    if (l->hist_n == STATE_HIST) {  /* keep the latest STATE_HIST cycles */
        memmove(l->hist_cycle, l->hist_cycle + 1, (STATE_HIST - 1) * sizeof l->hist_cycle[0]);
        memmove(l->hist_capacity, l->hist_capacity + 1, (STATE_HIST - 1) * sizeof l->hist_capacity[0]);
        l->hist_n--;
    }
    l->hist_cycle[l->hist_n] = c->cycle;
    l->hist_capacity[l->hist_n] = c->capacity_ah;
    l->hist_n++;
}

int main(int argc, char **argv) {
    const char *db = opt(argc, argv, "--db", "/tmp/bm/battery.db");
    const char *backend = opt(argc, argv, "--backend", "sqlite");
    long interval_ms = atol(opt(argc, argv, "--interval-ms", "1000"));
    int heavy = strcmp(opt(argc, argv, "--load", "normal"), "heavy") == 0;
    set_fifo_priority(PRIO_LEARNER);

    struct battery_state *st = NULL;
    for (int i = 0; i < 50 && !st; i++) {
        st = state_map(0);
        if (!st) usleep(100000);
    }
    store_t *s = store_open(db, backend);
    if (!st || !s) { fprintf(stderr, "learner: cannot start\n"); return 1; }
    seq_writer_recover(&st->l_seq);  /* if a previous learner died mid-write */

    struct sigaction sa = {.sa_handler = on_term};
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    struct model_state m;
    struct model_cfg cfg = model_cfg_default();
    model_init(&m, &cfg);
    static struct cycle_summary cs[MAX_CYCLES];
    static struct learner_part mine;  /* built here, published with the seqlock */
    mine.model.status = MODEL_LEARNING;
    mine.model.health_pct = mine.model.months_to_eol = -1;
    uint32_t next = 1;

    while (!stop) {
        double t0 = now_ms();
        uint32_t latest = store_max_cycle(s);  /* still being written */
        size_t n = 0;
        /* -ENOSPC still returns the first MAX_CYCLES: use them, catch up next round */
        int rc = latest > next ? store_query_cycles(s, next, cs, MAX_CYCLES, &n) : -1;
        if (rc == 0 || rc == -ENOSPC) {
            for (size_t i = 0; i < n && cs[i].cycle < latest; i++) {
                mine.model = model_update(&m, &cs[i]);
                if (cs[i].complete) remember(&mine, &cs[i]);
                next = cs[i].cycle + 1;
            }
        }
        if (heavy) store_query_cycles(s, 0, cs, MAX_CYCLES, &n);  /* the whole history again */
        mine.query_ms = (uint32_t)(now_ms() - t0);
        mine.rounds++;
        seq_begin(&st->l_seq);
        st->l = mine;
        seq_end(&st->l_seq);
        if (interval_ms > 0) usleep((useconds_t)interval_ms * 1000);
    }
    fprintf(stderr, "learner: %llu rounds, %u cycles learned, last round %u ms\n",
            (unsigned long long)mine.rounds, mine.model.cycles_seen, mine.query_ms);
    store_close(s);
    return 0;
}
