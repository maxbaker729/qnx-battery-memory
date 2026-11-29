/* dashd: the driver's screen. A tiny HTTP/1.0 server on port 8000 (QEMU
 * forwards it to the Mac's localhost:8000). It only reads the shared status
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
#include "ring.h"
#include "state.h"

#define PORT 8000

static const char *status_name(int s) {
    return s == MODEL_OK ? "OK" : s == MODEL_DRIFT ? "DRIFT" : "LEARNING";
}

/* JSON for /api/state; returns its length. */
static size_t state_json(char *out, size_t len, struct battery_state *st, ring *q) {
    struct guard_part g;
    struct learner_part l;
    state_read_guard(st, &g);
    state_read_learner(st, &l);
    char reason[sizeof l.model.reason * 2];
    size_t r = 0;
    for (const char *c = l.model.reason; *c && r + 2 < sizeof reason; c++) {
        if (*c == '"' || *c == '\\') reason[r++] = '\\';
        reason[r++] = *c;
    }
    reason[r] = 0;
    size_t n = (size_t)snprintf(out, len,
        "{\"health_pct\":%.2f,\"months_to_eol\":%.2f,\"status\":\"%s\",\"reason\":\"%s\","
        "\"cycles_seen\":%u,\"baseline_cycles\":%u,\"cycles_per_month\":%.0f,"
        "\"latest\":{\"cycle\":%u,\"volts\":%.3f,\"amps\":%.3f,\"temp_c\":%.2f},"
        "\"guard\":{\"n\":%llu,\"misses\":%llu,\"max_us\":%u,\"p99_us\":%u,\"alerts\":%llu,\"last_alert\":\"%s\",\"prio\":%d},"
        "\"ring_drops\":%llu,\"history\":[",
        l.model.health_pct, l.model.months_to_eol, status_name(l.model.status), reason,
        l.model.cycles_seen, model_cfg_default().baseline_cycles, model_cfg_default().cycles_per_month,
        g.latest.cycle, g.latest.volts, g.latest.amps, g.latest.temp_c,
        (unsigned long long)g.lat.n, (unsigned long long)g.lat.misses, g.lat.max_us, latency_p99_us(&g.lat),
        (unsigned long long)g.alerts, guard_action_name(g.last_alert), g.prio,
        (unsigned long long)(q ? ring_drops(q) : g.ring_drops));
    for (uint32_t i = 0; i < l.hist_n && n < len; i++)
        n += (size_t)snprintf(out + n, len - n, "%s[%u,%.4f]", i ? "," : "", l.hist_cycle[i], l.hist_capacity[i]);
    if (n < len) n += (size_t)snprintf(out + n, len - n, "]}");
    return n < len ? n : len - 1;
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
    ring *q = shm_map(RING_SHM, ring_bytes(RING_CAP), 0);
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
                reply(fd, "200 OK", "application/json", body, len);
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
