/* feed: replays a battery's recorded life as live readings, sending each
 * one to the guard at the recorded pace sped up `speed` times. Rests longer
 * than a minute are cut to a minute, so a 56-day test replays in minutes.
 *   feed --cell FILE.csv [--speed 1000] [--cycles N] */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#include "common.h"

#define MAX_GAP_MS 60000

static int parse(const char *line, struct reading *r) {
    unsigned long long t;
    unsigned cycle;
    char phase[16];
    float v, a, c;
    if (sscanf(line, "%llu,%u,%15[^,],%f,%f,%f", &t, &cycle, phase, &v, &a, &c) != 6) return -1;
    uint8_t p = strcmp(phase, "charge") == 0 ? PHASE_CHARGE
              : strcmp(phase, "discharge") == 0 ? PHASE_DISCHARGE : PHASE_REST;
    *r = (struct reading){t, cycle, p, v, a, c};
    return 0;
}

static struct timespec add_ms(struct timespec t, double ms) {
    long long ns = (long long)t.tv_nsec + (long long)(ms * 1e6);
    t.tv_sec += ns / 1000000000LL;
    t.tv_nsec = ns % 1000000000LL;
    return t;
}

int main(int argc, char **argv) {
    const char *cell = opt(argc, argv, "--cell", NULL);
    double speed = atof(opt(argc, argv, "--speed", "1000"));
    unsigned long max_cycles = strtoul(opt(argc, argv, "--cycles", "0"), NULL, 10);
    if (!cell || speed <= 0) { fprintf(stderr, "usage: feed --cell FILE.csv [--speed N] [--cycles N]\n"); return 2; }
    set_fifo_priority(PRIO_FEED);

    FILE *f = fopen(cell, "r");
    if (!f) { perror(cell); return 1; }
    int coid = -1;
    for (int i = 0; i < 50 && coid == -1; i++) {
        coid = name_open(NAME_GUARD, 0);
        if (coid == -1) usleep(100000);
    }
    if (coid == -1) { fprintf(stderr, "feed: no guard running\n"); return 1; }

    char line[256];
    if (!fgets(line, sizeof line, f)) return 1;  /* header */
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    double sim_ms = 0;
    uint64_t prev_t = 0, sent = 0, alerts = 0;
    int first = 1;

    while (fgets(line, sizeof line, f)) {
        struct msg_reading m = {.type = MSG_READING};
        if (parse(line, &m.r) != 0) continue;
        if (max_cycles && m.r.cycle > max_cycles) break;
        if (!first) {
            uint64_t dt = m.r.t_ms - prev_t;
            sim_ms += dt > MAX_GAP_MS ? MAX_GAP_MS : (double)dt;
        }
        first = 0;
        prev_t = m.r.t_ms;

        struct timespec due = add_ms(start, sim_ms / speed);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &due, NULL);

        struct msg_reply rep;
        m.sent_cycles = ClockCycles();
        if (MsgSend(coid, &m, sizeof m, &rep, sizeof rep) == -1) { perror("feed: MsgSend"); break; }
        sent++;
        if (rep.action != 0) alerts++;
    }
    struct timespec end;
    clock_gettime(CLOCK_MONOTONIC, &end);
    fprintf(stderr, "feed: sent %llu readings in %.1f s (%.0f simulated hours), %llu alerts\n",
            (unsigned long long)sent, (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9,
            sim_ms / 3.6e6, (unsigned long long)alerts);
    name_close(coid);
    return 0;
}
