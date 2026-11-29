/* dashd: the driver's screen. A tiny HTTP/1.0 server on port 8080 (QEMU
 * forwards it to the Mac's localhost:8080). It only reads the shared status
 * block, so a slow browser can never slow the guard.
 *   GET /            the page (web/index.html, built in)
 *   GET /api/state   the latest status as JSON */
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "common.h"
#include "index_html.h"  /* generated from web/index.html by xxd -i */
#include "jsonfmt.h"
#include "ring.h"
#include "state.h"

#define PORT 8080

static const char *status_name(int s) {
    return s == MODEL_OK ? "OK" : s == MODEL_DRIFT ? "DRIFT" : "LEARNING";
}

/* Appends to the JSON being built; the buffer is big enough for the
 * fixed fields plus STATE_HIST history entries. */
struct out { char *b; size_t len, n; };
static void put(struct out *o, const char *s) {
    size_t k = strlen(s);
    if (o->n + k < o->len) { memcpy(o->b + o->n, s, k); o->n += k; o->b[o->n] = 0; }
}
static void num(struct out *o, double v, int prec) {
    char t[48];
    json_num(t, sizeof t, v, prec);
    put(o, t);
}
static void uint_(struct out *o, unsigned long long v) {
    char t[32];
    snprintf(t, sizeof t, "%llu", v);
    put(o, t);
}

/* JSON for /api/state; returns its length, or 0 if the status block is
 * busy (a writer died mid-write and has not been restarted yet). */
static size_t state_json(char *buf, size_t len, struct battery_state *st, ring *q) {
    struct guard_part g;
    struct learner_part l;
    if (state_read_guard(st, &g) != 0 || state_read_learner(st, &l) != 0) return 0;
    struct out o = {buf, len, 0};
    char reason[sizeof l.model.reason * 6 + 3];
    json_str(reason, sizeof reason, l.model.reason);
    put(&o, "{\"health_pct\":"); num(&o, l.model.health_pct, 2);
    put(&o, ",\"months_to_eol\":"); num(&o, l.model.months_to_eol, 2);
    put(&o, ",\"status\":\""); put(&o, status_name(l.model.status));
    put(&o, "\",\"reason\":"); put(&o, reason);
    put(&o, ",\"cycles_seen\":"); uint_(&o, l.model.cycles_seen);
    put(&o, ",\"baseline_cycles\":"); uint_(&o, model_cfg_default().baseline_cycles);
    put(&o, ",\"cycles_per_month\":"); num(&o, model_cfg_default().cycles_per_month, 0);
    put(&o, ",\"latest\":{\"cycle\":"); uint_(&o, g.latest.cycle);
    put(&o, ",\"volts\":"); num(&o, g.latest.volts, 3);
    put(&o, ",\"amps\":"); num(&o, g.latest.amps, 3);
    put(&o, ",\"temp_c\":"); num(&o, g.latest.temp_c, 2);
    put(&o, "},\"guard\":{\"n\":"); uint_(&o, g.lat.n);
    put(&o, ",\"misses\":"); uint_(&o, g.lat.misses);
    put(&o, ",\"max_us\":"); uint_(&o, g.lat.max_us);
    put(&o, ",\"p99_us\":"); uint_(&o, latency_p99_us(&g.lat));
    put(&o, ",\"alerts\":"); uint_(&o, g.alerts);
    put(&o, ",\"last_alert\":\""); put(&o, guard_action_name(g.last_alert));
    put(&o, "\",\"prio\":"); num(&o, g.prio, 0);
    put(&o, "},\"ring_drops\":"); uint_(&o, q ? ring_drops(q) : g.ring_drops);
    put(&o, ",\"history\":[");
    for (uint32_t i = 0; i < l.hist_n && i < STATE_HIST; i++) {
        put(&o, i ? ",[" : "["); uint_(&o, l.hist_cycle[i]);
        put(&o, ","); num(&o, l.hist_capacity[i], 4); put(&o, "]");
    }
    put(&o, "]}");
    return o.n;
}

static void reply(int fd, const char *status, const char *type, const void *body, size_t len) {
    char head[256];
    int h = snprintf(head, sizeof head,
                     "HTTP/1.0 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n", status, type, len);
    if (write(fd, head, (size_t)h) == h) {
        const char *p = body;
        while (len > 0) {
            ssize_t w = write(fd, p, len);
            if (w <= 0) break;
            p += w;
            len -= (size_t)w;
        }
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);  /* a browser that hangs up must not kill us */
    set_fifo_priority(PRIO_DASHD);
    struct battery_state *st = NULL;
    for (int i = 0; i < 50 && !st; i++) {
        st = state_map(0);
        if (!st) usleep(100000);
    }
    void *ring_mem = shm_map(RING_SHM, ring_bytes(RING_CAP), 0);
    ring *q = ring_mem && ring_ready(ring_mem) ? ring_mem : NULL;
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int on = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (!st || srv < 0 || bind(srv, (struct sockaddr *)&a, sizeof a) != 0 || listen(srv, 8) != 0) {
        perror("dashd");
        return 1;
    }
    static char body[64 * 1024];
    for (;;) {
        int fd = accept(srv, NULL, NULL);
        if (fd < 0) { if (errno == EINTR) continue; perror("dashd: accept"); break; }
        struct timeval tv = {2, 0};  /* a silent client gets 2 s, then dropped */
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        char req[1024];
        ssize_t n = read(fd, req, sizeof req - 1);
        if (n > 0) {
            req[n] = 0;
            if (strncmp(req, "GET /api/state", 14) == 0) {
                size_t len = state_json(body, sizeof body, st, q);
                if (len) reply(fd, "200 OK", "application/json", body, len);
                else reply(fd, "503 Service Unavailable", "application/json", "{\"error\":\"busy\"}", 16);
            } else if (strncmp(req, "GET / ", 6) == 0 || strncmp(req, "GET /index.html", 15) == 0) {
                reply(fd, "200 OK", "text/html; charset=utf-8", index_html, index_html_len);
            } else {
                reply(fd, "404 Not Found", "text/plain", "not found\n", 10);
            }
        }
        close(fd);
    }
    return 1;
}
