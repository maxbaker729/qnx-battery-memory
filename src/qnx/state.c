#include "state.h"

#include <string.h>

#include "common.h"

#define READ_TRIES 200  /* x 1 ms */

struct battery_state *state_map(int create) {
    struct battery_state *s = shm_map(STATE_SHM, sizeof *s, create);
    if (s && create && atomic_load(&s->magic) != STATE_MAGIC) {
        memset(s, 0, sizeof *s);
        atomic_store(&s->magic, STATE_MAGIC);
    }
    if (s && !create && atomic_load(&s->magic) != STATE_MAGIC) return NULL;  /* not ready yet */
    return s;
}

int state_read_guard(struct battery_state *s, struct guard_part *out) {
    return seq_read(&s->g_seq, out, &s->g, sizeof *out, READ_TRIES);
}

int state_read_learner(struct battery_state *s, struct learner_part *out) {
    return seq_read(&s->l_seq, out, &s->l, sizeof *out, READ_TRIES);
}
