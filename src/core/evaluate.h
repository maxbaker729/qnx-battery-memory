/* How early the learner warns, against a fixed threshold rule, on one
 * battery's cycle history (plan Task 12). */
#ifndef EVALUATE_H
#define EVALUATE_H

#include <stddef.h>
#include <stdint.h>

#include "cycles.h"
#include "model.h"

struct eval_cfg {
    float rated_ah;        /* NASA's cells: 2.0 Ah */
    float fixed_fraction;  /* the fixed rule warns below this share of rated */
    float eol_ah;          /* end of life: NASA's 1.4 Ah (30% fade) */
    uint32_t eol_confirm;  /* complete cycles in a row below eol_ah */
};

struct eval_cfg eval_cfg_default(void);

#define EVAL_NEVER (-1)
#define EVAL_HISTORIES 3   /* false-alarm counts after 20, 50, 100 cycles */

struct eval_result {
    uint32_t cycles;                 /* complete cycles in the history */
    int32_t eol_cycle;               /* first of eol_confirm cycles below eol_ah */
    int32_t learned_cycle;           /* first cycle the learner reported drift */
    int32_t fixed_cycle;             /* first cycle below fixed_fraction x rated */
    uint32_t retracted[EVAL_HISTORIES];  /* drift warnings later withdrawn, started after 20/50/100 cycles */
};

struct eval_result evaluate_cell(const struct cycle_summary *c, size_t n,
                                 const struct model_cfg *mc, const struct eval_cfg *ec);

#endif
