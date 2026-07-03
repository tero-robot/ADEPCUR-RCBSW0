#ifndef ROVER_TEST_CHECK_H
#define ROVER_TEST_CHECK_H

/* Minimal dependency-free unit-test harness (no network needed to fetch one).
 * Each test file defines `static void run_tests(void)` and ends with TEST_MAIN().
 */
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond)                                                            \
    do {                                                                      \
        g_checks++;                                                           \
        if (!(cond)) {                                                        \
            g_fails++;                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                     \
    } while (0)

#define CHECK_EQ(a, b)                                                        \
    do {                                                                      \
        long _a = (long)(a);                                                  \
        long _b = (long)(b);                                                  \
        g_checks++;                                                           \
        if (_a != _b) {                                                       \
            g_fails++;                                                        \
            fprintf(stderr, "FAIL %s:%d: %s (%ld) != %s (%ld)\n",             \
                    __FILE__, __LINE__, #a, _a, #b, _b);                      \
        }                                                                     \
    } while (0)

#define TEST_MAIN()                                                           \
    int main(void)                                                            \
    {                                                                         \
        run_tests();                                                          \
        printf("%s: %d checks, %d failure(s)\n", __FILE__, g_checks, g_fails);\
        return g_fails ? 1 : 0;                                               \
    }

#endif /* ROVER_TEST_CHECK_H */
