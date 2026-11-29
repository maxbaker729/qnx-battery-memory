/* guard: checks every reading against hard limits within a deadline.
 * Top priority. Receives readings from feed by MsgSend, records its own
 * reaction time, hands each reading to the recorder through the shared ring,
 * and never touches storage. It never sends a message to a lower-priority
 * process: the recorder is woken with MsgDeliverEvent, which cannot block.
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

    void *ring_mem = shm_map(RING_SHM, ring_bytes(RING_CAP), 1);
    struct battery_state *st = state_map(1);
    if (!ring_mem || !st) { perror("guard: shared memory"); return 1; }
    ring *q = ring_attach(ring_mem, RING_CAP);  /* a restarted guard keeps the ring */
    seq_writer_recover(&st->g_seq);             /* if a previous guard died mid-write */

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
    rcvid_t rec_rcvid = 0;  /* the recorder that registered its wake-up event */
    struct sigevent rec_ev;
    uint64_t n = 0;
    union {
        uint16_t type;
        struct _pulse pulse;
        struct msg_reading m;
        struct msg_register reg;
    } msg;

    while (!stop) {
        struct _msg_info info;
        rcvid_t rcvid = MsgReceive(att->chid, &msg, sizeof msg, &info);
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
        if (msg.type == MSG_REGISTER && (size_t)info.msglen >= sizeof msg.reg) {
            rec_ev = msg.reg.ev;  /* kept, with its rcvid, for MsgDeliverEvent */
            rec_rcvid = rcvid;
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (msg.type != MSG_READING || (size_t)info.msglen < sizeof msg.m) { MsgError(rcvid, EINVAL); continue; }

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

        /* Wake the recorder every 32 readings. MsgDeliverEvent never blocks;
         * the pulse carries the priority the recorder chose (its own). */
        if (rec_rcvid && n % 32 == 0 && MsgDeliverEvent(rec_rcvid, &rec_ev) == -1)
            rec_rcvid = 0;  /* the recorder is gone; a new one will register */
        n++;
    }

    struct guard_part g = st->g;  /* the only writer: no lock needed */
    fprintf(stderr, "guard: %llu readings, %llu missed deadlines, max %u us, p99 %u us, %llu alerts, prio %d\n",
            (unsigned long long)g.lat.n, (unsigned long long)g.lat.misses, g.lat.max_us,
            latency_p99_us(&g.lat), (unsigned long long)g.alerts, prio);
    name_detach(att, 0);
    return 0;
}
