/* bmstat: prints the shared status block as JSON (for tests and the proof).
 *   bmstat [--hist]
 *   bmstat --max-cycle DB     the highest cycle stored (guest has no sqlite3 CLI)
 *   bmstat --count DB         readings stored */
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "jsonfmt.h"
#include "ring.h"
#include "state.h"
#include "store.h"

static const char *status_name(int s) {
    return s == MODEL_OK ? "OK" : s == MODEL_DRIFT ? "DRIFT" : "LEARNING";
}

static const char *n3(double v) {  /* a number, or null if not finite */
    static char b[4][48];
    static int k;
    k = (k + 1) % 4;
    json_num(b[k], sizeof b[k], v, 3);
    return b[k];
}

int main(int argc, char **argv) {
    if (argc > 2 && (strcmp(argv[1], "--max-cycle") == 0 || strcmp(argv[1], "--count") == 0)) {
        store_t *s = store_open(argv[2], "sqlite");
        if (!s) return 1;
        if (argv[1][2] == 'm') printf("%u\n", store_max_cycle(s));
        else printf("%llu\n", (unsigned long long)store_count(s));
        store_close(s);
        return 0;
    }
    struct battery_state *st = state_map(0);
    if (!st) { fprintf(stderr, "bmstat: no %s (is the guard running?)\n", STATE_SHM); return 1; }
    struct guard_part g;
    struct learner_part l;
    if (state_read_guard(st, &g) != 0 || state_read_learner(st, &l) != 0) {
        fprintf(stderr, "bmstat: status block busy (a writer died mid-write?)\n");
        return 1;
    }

    printf("{\"guard\":{\"n\":%llu,\"misses\":%llu,\"max_us\":%u,\"p99_us\":%u,\"prio\":%d,\"alerts\":%llu,"
           "\"last_alert\":\"%s\",\"hist\":[",
           (unsigned long long)g.lat.n, (unsigned long long)g.lat.misses, g.lat.max_us,
           latency_p99_us(&g.lat), g.prio, (unsigned long long)g.alerts, guard_action_name(g.last_alert));
    for (int b = 0; b < 64; b++) printf("%s%u", b ? "," : "", g.lat.hist[b]);
    /* Read drops from the ring itself: the recorder may have missed more
     * after the guard's last update. */
    void *ring_mem = shm_map(RING_SHM, ring_bytes(RING_CAP), 0);
    ring *q = ring_mem && ring_ready(ring_mem) ? ring_mem : NULL;
    printf("]},\"ring_drops\":%llu,", (unsigned long long)(q ? ring_drops(q) : g.ring_drops));
    printf("\"latest\":{\"t_ms\":%llu,\"cycle\":%u,\"volts\":%s,\"amps\":%s,\"temp_c\":%s},",
           (unsigned long long)g.latest.t_ms, g.latest.cycle, n3(g.latest.volts), n3(g.latest.amps), n3(g.latest.temp_c));
    char reason[sizeof l.model.reason * 6 + 3];
    json_str(reason, sizeof reason, l.model.reason);
    printf("\"model\":{\"status\":\"%s\",\"health_pct\":%s,\"months_to_eol\":%s,\"cycles_seen\":%u,\"reason\":%s",
           status_name(l.model.status), n3(l.model.health_pct), n3(l.model.months_to_eol), l.model.cycles_seen, reason);
    printf("},\"learner\":{\"rounds\":%llu,\"query_ms\":%u}", (unsigned long long)l.rounds, l.query_ms);
    if (argc > 1 && strcmp(argv[1], "--hist") == 0) {
        printf(",\"history\":[");
        for (uint32_t i = 0; i < l.hist_n; i++)
            printf("%s[%u,%s]", i ? "," : "", l.hist_cycle[i], n3(l.hist_capacity[i]));
        printf("]");
    }
    printf("}\n");
    return 0;
}
