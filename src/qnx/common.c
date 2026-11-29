#include "common.h"

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syspage.h>
#include <unistd.h>

int set_fifo_priority(int prio) {
    struct sched_param p = {.sched_priority = prio};
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &p);
}

uint32_t cycles_to_us(uint64_t from, uint64_t to) {
    uint64_t cps = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    uint64_t us = (to - from) * 1000000ull / cps;
    return us > UINT32_MAX ? UINT32_MAX : (uint32_t)us;
}

void *shm_map(const char *name, size_t bytes, int create) {
    int fd = shm_open(name, create ? O_RDWR | O_CREAT : O_RDWR, 0666);
    if (fd < 0) return NULL;
    if (create && ftruncate(fd, (off_t)bytes) != 0) { close(fd); return NULL; }
    void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    return p == MAP_FAILED ? NULL : p;
}

const char *opt(int argc, char **argv, const char *name, const char *fallback) {
    for (int i = 1; i + 1 < argc; i++)
        if (strcmp(argv[i], name) == 0) return argv[i + 1];
    return fallback;
}
