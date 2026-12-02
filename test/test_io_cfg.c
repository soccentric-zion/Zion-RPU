/**
 * @file test_io_cfg.c
 * @brief I/O sampler and config validation tests.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#include "harness.h"
#include "zion/rpu/zl_cfg.h"
#include "zion/rpu/zl_io.h"

static void mk(zl_io_t *io, uint32_t deb)
{
    zl_io_cfg_t c = {.input_mask = 0xFu, .writable_mask = 0xF0u, .debounce_samples = deb};
    zl_io_init(io, &c, 1000);
}

static void test_debounce(void)
{
    zl_io_t io;
    uint64_t t = 0;
    mk(&io, 3);
    CHECK_EQ(zl_io_sample(&io, t += 1000, 0x1), 0u); /* 1st sample of change */
    CHECK_EQ(zl_io_sample(&io, t += 1000, 0x1), 0u);
    CHECK_EQ(zl_io_sample(&io, t += 1000, 0x1), 0x1u); /* 3rd: accepted */
    CHECK_EQ(io.stable, 0x1u);
    /* bounce: change that does not persist is rejected */
    CHECK_EQ(zl_io_sample(&io, t += 1000, 0x0), 0u);
    CHECK_EQ(zl_io_sample(&io, t += 1000, 0x1), 0u);
    CHECK_EQ(io.stable, 0x1u);
    CHECK_EQ(zl_io_take_edges(&io), 0x1u);
    CHECK_EQ(zl_io_take_edges(&io), 0u);
}

static void test_input_mask(void)
{
    zl_io_t io;
    mk(&io, 1);
    CHECK_EQ(zl_io_sample(&io, 1000, 0xFFFFFFFFu), 0xFu);
    CHECK_EQ(io.stable, 0xFu);
}

static void test_jitter_and_overrun(void)
{
    zl_io_t io;
    mk(&io, 1);
    (void)zl_io_sample(&io, 1000, 0);
    (void)zl_io_sample(&io, 2000, 0); /* exact */
    CHECK_EQ(io.jitter_max_us, 0u);
    (void)zl_io_sample(&io, 3030, 0); /* 30 us late */
    CHECK_EQ(io.jitter_max_us, 30u);
    CHECK_EQ(io.overruns, 0u);
    (void)zl_io_sample(&io, 6030, 0); /* 3 ms gap: overrun */
    CHECK_EQ(io.overruns, 1u);
    CHECK_EQ(io.jitter_max_us, 2000u);
    zl_io_set_period(&io, 500); /* period change does not count as jitter */
    (void)zl_io_sample(&io, 7000, 0);
    CHECK_EQ(io.jitter_max_us, 2000u);
}

static void test_outputs(void)
{
    zl_io_t io;
    uint32_t out = 0;
    mk(&io, 1);
    CHECK_EQ(zl_io_set_output(&io, 0x30, 0x10, &out), ZL_RES_OK);
    CHECK_EQ(out, 0x10u);
    CHECK_EQ(zl_io_set_output(&io, 0x20, 0x20, &out), ZL_RES_OK);
    CHECK_EQ(out, 0x30u);
    CHECK_EQ(zl_io_set_output(&io, 0x01, 0x01, &out), ZL_RES_NOT_PERMITTED); /* input pin */
    CHECK_EQ(io.outputs, 0x30u);
    zl_io_sample_t s;
    zl_io_make_sample(&io, 5, &s);
    CHECK_EQ(s.outputs, 0x30u);
    CHECK_EQ(s.sample_seq, 0u);
    zl_io_make_sample(&io, 6, &s);
    CHECK_EQ(s.sample_seq, 1u);
}

static void test_cfg(void)
{
    zl_cfg_t c;
    zl_set_config_t r;
    zl_cfg_defaults(&c);
    memset(&r, 0, sizeof(r));
    CHECK_EQ(zl_cfg_apply(&c, &r), ZL_RES_OK); /* all zero = unchanged */
    CHECK_EQ(c.heartbeat_period_ms, 1000u);
    r.heartbeat_period_ms = 250;
    r.io_period_us = 500;
    CHECK_EQ(zl_cfg_apply(&c, &r), ZL_RES_OK);
    CHECK_EQ(c.heartbeat_period_ms, 250u);
    CHECK_EQ(c.io_period_us, 500u);
    CHECK_EQ(c.miss_threshold, 3u);
    /* atomic: one bad field rejects the whole request */
    r.heartbeat_period_ms = 400;
    r.miss_threshold = 1;
    CHECK_EQ(zl_cfg_apply(&c, &r), ZL_RES_BAD_ARGUMENT);
    CHECK_EQ(c.heartbeat_period_ms, 250u);
    memset(&r, 0, sizeof(r));
    r.heartbeat_period_ms = 50;
    CHECK_EQ(zl_cfg_apply(&c, &r), ZL_RES_BAD_ARGUMENT);
    memset(&r, 0, sizeof(r));
    r.io_period_us = 10;
    CHECK_EQ(zl_cfg_apply(&c, &r), ZL_RES_BAD_ARGUMENT);
    memset(&r, 0, sizeof(r));
    r.io_report_period_ms = 5;
    CHECK_EQ(zl_cfg_apply(&c, &r), ZL_RES_BAD_ARGUMENT);
}

void run_io_cfg_tests(void)
{
    RUN(test_debounce);
    RUN(test_input_mask);
    RUN(test_jitter_and_overrun);
    RUN(test_outputs);
    RUN(test_cfg);
}
