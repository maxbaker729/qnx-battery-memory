/* Tiny test harness. Each tests/test_*.c file builds into its own program.
 * TEST(name) registers a test; CHECK and CHECK_NEAR record failures.
 * The program exits non-zero if any check failed. */
#ifndef TEST_H
#define TEST_H

#include <math.h>
#include <stdio.h>

typedef void (*test_fn)(void);

static struct { const char *name; test_fn fn; } test_list_[256];
static int test_count_;
static int test_failed_now_;

#define TEST(tname)                                                       \
    static void test_##tname(void);                                       \
    __attribute__((constructor)) static void register_##tname(void) {     \
        test_list_[test_count_].name = #tname;                            \
        test_list_[test_count_].fn = test_##tname;                        \
        test_count_++;                                                    \
    }                                                                     \
    static void test_##tname(void)

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            test_failed_now_ = 1;                                         \
        }                                                                 \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                             \
    do {                                                                  \
        double a_ = (a), b_ = (b);                                        \
        if (!(fabs(a_ - b_) <= (eps))) {                                  \
            printf("  FAIL %s:%d: %s = %g, expected %g (eps %g)\n",       \
                   __FILE__, __LINE__, #a, a_, b_, (double)(eps));        \
            test_failed_now_ = 1;                                         \
        }                                                                 \
    } while (0)

int main(void) {
    int passed = 0, failed = 0;
    for (int i = 0; i < test_count_; i++) {
        test_failed_now_ = 0;
        test_list_[i].fn();
        if (test_failed_now_) {
            printf("FAIL %s\n", test_list_[i].name);
            failed++;
        } else {
            passed++;
        }
    }
    printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}

#endif
