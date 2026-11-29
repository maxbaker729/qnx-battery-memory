/* recorder: keeps the battery's lifelong history. Woken by the guard's
 * pulse (or every 200 ms), it drains the shared ring in batches and appends
 * them to storage. A failed write is logged and retried on the next wake-up;
 * the guard never waits for it. Restarted, it resumes from the position it
 * saved in the ring; whatever was overwritten meanwhile counts as dropped,
 * and anything already stored is skipped.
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
        ring_save_cursor(q, *cursor);  /* everything before here is stored */
        int full = pending == BATCH;
        pending = 0;
        if (!full) return;
    }
}

int main(int argc, char **argv) {
    const char *db = opt(argc, argv, "--db", "/tmp/bm/battery.db");
    const char *backend = opt(argc, argv, "--backend", "sqlite");
    set_fifo_priority(PRIO_RECORDER);

    ring *q = NULL;  /* wait until the guard has set the ring up */
    for (int i = 0; i < 50 && !q; i++) {
        void *mem = shm_map(RING_SHM, ring_bytes(RING_CAP), 0);
        if (mem && ring_ready(mem)) q = mem;
        else usleep(100000);
    }
    store_t *s = store_open(db, backend);
    if (!q || !s) { fprintf(stderr, "recorder: cannot start (ring %p, store %p)\n", (void *)q, (void *)s); return 1; }

    struct sigaction sa = {.sa_handler = on_term};
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    /* Resume where the last recorder saved its position. The scans below
     * can be slow on a long history; the guard does not wait for them. */
    uint64_t cursor = ring_saved_cursor(q);
    /* t_ms starts at 0, so "newest is 0" cannot mean "nothing stored". */
    resuming = store_count(s) > 0;
    last_t = store_max_t_ms(s);

    /* Our own channel, for the guard's wake-up pulse, registered with it. */
    int chid = ChannelCreate(0);
    int self = chid == -1 ? -1 : ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    int guard = -1;
    for (int i = 0; i < 50 && guard == -1; i++) {
        guard = name_open(NAME_GUARD, 0);
        if (guard == -1) usleep(100000);
    }
    struct msg_register reg = {.type = MSG_REGISTER};
    SIGEV_PULSE_INIT(&reg.ev, self, PRIO_RECORDER, PULSE_NEW_READINGS, 0);
    if (self == -1 || guard == -1 || MsgRegisterEvent(&reg.ev, guard) == -1 ||
        MsgSend(guard, &reg, sizeof reg, NULL, 0) == -1) {
        perror("recorder: registering with the guard");
        return 1;
    }
    struct _pulse pulse;
    while (!stop) {
        uint64_t timeout_ns = 200000000ull;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &timeout_ns, NULL);
        rcvid_t rcvid = MsgReceive(chid, &pulse, sizeof pulse, NULL);
        if (rcvid > 0) { MsgError(rcvid, ENOSYS); continue; }  /* only pulses expected */
        drain(q, &cursor, s);  /* on a pulse, a timeout or a signal */
    }
    drain(q, &cursor, s);
    fprintf(stderr, "recorder: stored %llu readings, %llu failed writes, %llu already stored, up to cycle %u\n",
            (unsigned long long)stored, (unsigned long long)errors, (unsigned long long)skipped,
            store_max_cycle(s));
    store_close(s);
    name_close(guard);
    return 0;
}
