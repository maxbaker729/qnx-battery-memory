/* recorder: keeps the battery's lifelong history. Woken by the guard's
 * pulse (or every 200 ms), it drains the shared ring in batches and appends
 * them to storage. A failed write is logged and retried on the next wake-up;
 * the guard never waits for it. Restarted, it picks up from the oldest
 * reading still in the ring and skips what is already stored.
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

static uint64_t stored, errors, skipped;
static uint64_t last_t;   /* newest t_ms stored */
static int resuming;      /* the store already held readings at start */
static struct reading batch[BATCH];
static size_t pending;    /* readings in batch[] not yet stored */

static void drain(ring *q, uint64_t *cursor, store_t *s) {
    for (;;) {
        struct reading r;
        while (pending < BATCH && ring_read(q, cursor, &r) == 0) {
            if (resuming && r.t_ms <= last_t) { skipped++; continue; }  /* stored before a restart */
            batch[pending++] = r;
        }
        if (pending == 0) return;
        int rc = store_append(s, batch, pending);
        if (rc != 0) {  /* keep the batch; try again at the next wake-up */
            if (errors++ % 100 == 0)
                fprintf(stderr, "recorder: write failed (%d), %llu failures so far; will retry\n",
                        rc, (unsigned long long)errors);
            return;
        }
        stored += pending;
        last_t = batch[pending - 1].t_ms;
        resuming = 1;
        int full = pending == BATCH;
        pending = 0;
        if (!full) return;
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

    /* Resume: the oldest reading still in the ring, minus what is stored. */
    uint64_t head = atomic_load(&q->head);
    uint64_t cursor = head > q->cap ? head - q->cap : 0;
    /* t_ms starts at 0, so "newest is 0" cannot mean "nothing stored". */
    resuming = store_count(s) > 0;
    last_t = store_max_t_ms(s);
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
    fprintf(stderr, "recorder: stored %llu readings, %llu failed writes, %llu already stored, up to cycle %u\n",
            (unsigned long long)stored, (unsigned long long)errors, (unsigned long long)skipped,
            store_max_cycle(s));
    store_close(s);
    name_detach(att, 0);
    return 0;
}
