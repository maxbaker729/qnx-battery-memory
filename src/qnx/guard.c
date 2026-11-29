/* guard: checks every reading against hard limits within a deadline.
 * Top priority. Receives readings from feed by MsgSend, records its own
 * reaction time, hands each reading to the recorder through the shared ring,
 * and never touches storage.
 *   guard [--prio 50]      (the overload proof's "unprotected" run uses 8) */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "common.h"
#include "guard_logic.h"
#include "ring.h"
#include "state.h"

static volatile sig_atomic_t stop;
static void on_term(int sig) { (void)sig; stop = 1; }

int main(int argc, char **argv) {
    int prio = atoi(opt(argc, argv, "--prio", "50"));
    if (set_fifo_priority(prio) != 0) { fprintf(stderr, "guard: cannot run at priority %d\n", prio); return 1; }

    ring *q = shm_map(RING_SHM, ring_bytes(RING_CAP), 1);
    struct battery_state *st = state_map(1);
    if (!q || !st) { perror("guard: shared memory"); return 1; }
    ring_init(q, RING_CAP);

    /* Fixed priority: the guard runs at its own priority, never at the
     * priority of whoever sends to it. */
    int chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT);
    dispatch_t *dpp = chid == -1 ? NULL : dispatch_create_channel(chid, DISPATCH_FLAG_NOLOCK);
    name_attach_t *att = dpp ? name_attach(dpp, NAME_GUARD, 0) : NULL;
    if (!att) { perror("guard: name_attach"); return 1; }

    struct sigaction sa = {.sa_handler = on_term};
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    struct limits lim = limits_default();
    int rec_coid = -1;
    uint64_t n = 0;
    union {
        uint16_t type;
        struct _pulse pulse;
        struct msg_reading m;
    } msg;

    while (!stop) {
        int rcvid = MsgReceive(att->chid, &msg, sizeof msg, NULL);
        if (rcvid == -1) {
            if (errno == EINTR) continue;
            perror("guard: MsgReceive");
            break;
        }
        if (rcvid == 0) {  /* a pulse */
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(msg.pulse.scoid);
            continue;
        }
        if (msg.type == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }  /* name_open */
        if (msg.type != MSG_READING) { MsgError(rcvid, ENOSYS); continue; }

        enum guard_action a = guard_check(&lim, &msg.m.r);
        uint32_t us = cycles_to_us(msg.m.sent_cycles, ClockCycles());
        ring_push(q, &msg.m.r);

        seq_begin(&st->g_seq);
        st->g.latest = msg.m.r;
        latency_add(&st->g.lat, us, GUARD_DEADLINE_US);
        st->g.ring_drops = ring_drops(q);
        st->g.prio = prio;
        if (a != GUARD_OK) { st->g.alerts++; st->g.last_alert = a; }
        seq_end(&st->g_seq);

        struct msg_reply rep = {a};
        MsgReply(rcvid, EOK, &rep, sizeof rep);

        /* Wake the recorder every 32 readings, at the recorder's own
         * priority (a pulse otherwise carries the sender's). */
        if (rec_coid < 0 && n % 1024 == 0) rec_coid = name_open(NAME_RECORDER, 0);
        if (rec_coid >= 0 && n % 32 == 0 &&
            MsgSendPulse(rec_coid, PRIO_RECORDER, PULSE_NEW_READINGS, 0) == -1) {
            name_close(rec_coid);
            rec_coid = -1;
        }
        n++;
    }

    struct guard_part g;
    state_read_guard(st, &g);
    fprintf(stderr, "guard: %llu readings, %llu missed deadlines, max %u us, p99 %u us, %llu alerts, prio %d\n",
            (unsigned long long)g.lat.n, (unsigned long long)g.lat.misses, g.lat.max_us,
            latency_p99_us(&g.lat), (unsigned long long)g.alerts, prio);
    name_detach(att, 0);
    return 0;
}
