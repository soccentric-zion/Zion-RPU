/**
 * @file test_main.c
 * @brief Test runner.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#include "harness.h"

int g_tests_run, g_tests_failed, g_checks_failed;

int main(void)
{
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    run_codec_tests();
    run_link_tests();
    run_io_cfg_tests();
    run_engine_tests();
    run_ipc_tests();
    (void)printf("\n%d tests, %d failed\n", g_tests_run, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}
