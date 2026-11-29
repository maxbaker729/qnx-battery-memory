/* One battery sample, as replayed by feed and stored by recorder.
 * Matches a row of data/cells/<cell>.csv. */
#ifndef READING_H
#define READING_H

#include <stdint.h>

enum phase { PHASE_REST = 0, PHASE_CHARGE = 1, PHASE_DISCHARGE = 2 };

struct reading {
    uint64_t t_ms;   /* since the cell's first operation, always increasing */
    uint32_t cycle;
    uint8_t phase;   /* enum phase */
    float volts;
    float amps;      /* negative while discharging */
    float temp_c;
};

#endif
