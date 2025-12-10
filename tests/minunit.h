#ifndef MINUNIT_H
#define MINUNIT_H

#include <stdio.h>

static int mu_tests_run = 0;
static int mu_tests_failed = 0;

#define mu_assert(message, test) do { \
    if (!(test)) { \
        printf("  [FAIL] %s\n", message); \
        mu_tests_failed++; \
        return message; \
    } \
} while (0)

#define mu_run_test(test) do { \
    const char *msg = test(); \
    mu_tests_run++; \
    if (msg) return msg; \
} while (0)

static inline void mu_report(void) {
    if (mu_tests_failed == 0) {
        printf("All tests passed (%d tests)\n", mu_tests_run);
    } else {
        printf("%d tests run, %d failed\n", mu_tests_run, mu_tests_failed);
    }
}

#endif // MINUNIT_H
