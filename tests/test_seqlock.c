#include <errno.h>
#include <string.h>

#include "seqlock.h"
#include "test.h"

TEST(seqlock_copy) {
    _Atomic uint32_t seq = 0;
    int src = 42, dst = 0;
    seq_begin(&seq); seq_end(&seq);
    CHECK(seq_read(&seq, &dst, &src, sizeof src, 5) == 0 && dst == 42);
}

TEST(seqlock_writer_died_mid_write_reader_gives_up) {
    _Atomic uint32_t seq = 0;
    int src = 1, dst = 0;
    seq_begin(&seq);  /* ...and the writer crashed */
    CHECK(seq_read(&seq, &dst, &src, sizeof src, 3) == -EAGAIN);
}

TEST(seqlock_restarted_writer_recovers) {
    _Atomic uint32_t seq = 0;
    int src = 7, dst = 0;
    seq_begin(&seq);         /* crashed mid-write */
    seq_writer_recover(&seq);
    CHECK(seq_read(&seq, &dst, &src, sizeof src, 3) == 0 && dst == 7);
    seq_writer_recover(&seq);  /* even already: no change */
    CHECK((atomic_load(&seq) & 1) == 0);
}
