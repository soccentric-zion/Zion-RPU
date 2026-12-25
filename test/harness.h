/**
 * @file harness.h
 * @brief Minimal dependency-free unit test harness (runs on host and could run on target).
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#ifndef ZION_RPU_TEST_HARNESS_H
#define ZION_RPU_TEST_HARNESS_H

#include <stdio.h>
#include <string.h>

extern int g_tests_run, g_tests_failed, g_checks_failed;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            (void)fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                    \
            g_checks_failed++;                                                                                         \
        }                                                                                                              \
    } while (0)

#define CHECK_EQ(a, b) CHECK((a) == (b))
#define CHECK_STR(a, b) CHECK(strcmp((a), (b)) == 0)

#define RUN(fn)                                                                                                        \
    do {                                                                                                               \
        int before_ = g_checks_failed;                                                                                 \
        g_tests_run++;                                                                                                 \
        fn();                                                                                                          \
        if (g_checks_failed != before_) {                                                                              \
            g_tests_failed++;                                                                                          \
            (void)fprintf(stderr, "FAILED: %s\n", #fn);                                                                \
        } else {                                                                                                       \
            (void)printf("ok   %s\n", #fn);                                                                            \
        }                                                                                                              \
    } while (0)

void run_codec_tests(void);
void run_link_tests(void);
void run_io_cfg_tests(void);
void run_engine_tests(void);
void run_ipc_tests(void);

#endif
