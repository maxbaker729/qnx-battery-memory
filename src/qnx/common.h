/* Names, priorities and messages shared by the Battery Memory processes. */
#ifndef BM_COMMON_H
#define BM_COMMON_H

#include <stdint.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>

#include "reading.h"

#define NAME_GUARD    "battery/guard"
#define NAME_RECORDER "battery/recorder"
#define RING_SHM      "/battery.ring"   /* /dev/shmem/battery.ring */
#define STATE_SHM     "/battery.state"  /* /dev/shmem/battery.state */
#define RING_CAP      4096

/* SCHED_FIFO priorities: the guard above everything it shares a CPU with. */
enum { PRIO_GUARD = 50, PRIO_FEED = 40, PRIO_DASHD = 15, PRIO_RECORDER = 12, PRIO_LEARNER = 8 };

/* The recorder is told "new readings in the ring" with this pulse. */
enum { PULSE_NEW_READINGS = _PULSE_CODE_MINAVAIL + 1 };

/* feed -> guard */
#define MSG_READING (_IO_MAX + 1)
struct msg_reading {
    uint16_t type;          /* MSG_READING */
    uint16_t zero[3];
    uint64_t sent_cycles;   /* ClockCycles() when feed sent it */
    struct reading r;
};
struct msg_reply {
    int32_t action;         /* enum guard_action */
};

/* Run the calling thread at SCHED_FIFO `prio`. Returns 0 or an errno. */
int set_fifo_priority(int prio);
/* Microseconds between two ClockCycles() values. */
uint32_t cycles_to_us(uint64_t from, uint64_t to);
/* Create or open (create = 0) a shared memory object and map it. */
void *shm_map(const char *name, size_t bytes, int create);
/* Parse "--name value" style options: returns the value or `fallback`. */
const char *opt(int argc, char **argv, const char *name, const char *fallback);

#endif
