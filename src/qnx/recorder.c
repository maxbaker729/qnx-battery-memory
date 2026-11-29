/* recorder: keeps the battery's lifelong history. Woken by the guard's
 * pulse (or every 200 ms), it drains the shared ring in batches and appends
 * them to storage. A failed write is logged and the recorder carries on;
 * the guard never waits for it.
 *   recorder [--db /tmp/bm/battery.db] [--backend sqlite|duckdb] */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <unistd.h>

#include "common.h"
#include "ring.h"
#include "store.h"

#define BATCH 256

static volatile sig_atomic_t stop;
static void on_term(int sig) { (void)sig; stop = 1; }

static uint64_t stored, errors;

static void drain(ring *q, uint64_t *cursor, store_t *s) {
    static struct reading batch[BATCH];
    for (;;) {
        size_t n = 0;
        while (n < BATCH && ring_read(q, cursor, &batch[n]) == 0) n++;
        if (n == 0) return;
        int rc = store_append(s, batch, n);
        if (rc == 0) stored += n;
        else if (errors++ % 100 == 0)
            fprintf(stderr, "recorder: write failed (%d), %llu failures so far; carrying on\n",
                    rc, (unsigned long long)errors);
        if (n < BATCH) return;
    }
}

int main(int argc, char **argv) {
    const char *db = opt(argc, argv, "--db", "/tmp/bm/battery.db");
    const char *backend = opt(argc, argv, "--backend", "sqlite");
    set_fifo_priority(PRIO_RECORDER);

    ring *q = NULL;
    for (int i = 0; i < 50 && !q; i++) {
        q = shm_map(RING_SHM, ring_bytes(RING_CAP), 0);
        if (!q) usleep(100000);
    }
    store_t *s = store_open(db, backend);
    name_attach_t *att = name_attach(NULL, NAME_RECORDER, 0);
    if (!q || !s || !att) { fprintf(stderr, "recorder: cannot start (ring %p, store %p)\n", (void *)q, (void *)s); return 1; }

    struct sigaction sa = {.sa_handler = on_term};
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    uint64_t cursor = atomic_load(&q->head);  /* only what arrives from now on */
    union {
        uint16_t type;
        struct _pulse pulse;
    } msg;
    while (!stop) {
        uint64_t timeout_ns = 200000000ull;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &timeout_ns, NULL);
        int rcvid = MsgReceive(att->chid, &msg, sizeof msg, NULL);
        if (rcvid > 0) {  /* name_open's connect message, or anything else */
            if (msg.type == _IO_CONNECT) MsgReply(rcvid, EOK, NULL, 0);
            else MsgError(rcvid, ENOSYS);
            continue;
        }
        if (rcvid == 0 && msg.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(msg.pulse.scoid);
        drain(q, &cursor, s);  /* on a pulse, a timeout or a signal */
    }
    drain(q, &cursor, s);
    fprintf(stderr, "recorder: stored %llu readings, %llu failed writes, up to cycle %u\n",
            (unsigned long long)stored, (unsigned long long)errors, store_max_cycle(s));
    store_close(s);
    name_detach(att, 0);
    return 0;
}
