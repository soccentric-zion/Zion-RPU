/**
 * @file test_link.c
 * @brief Link state machine tests.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#include "harness.h"
#include "zion/rpu/zl_link.h"

static void test_down_is_inert(void)
{
    zl_link_t l;
    zl_link_init(&l, 1000, 3);
    CHECK_EQ(l.state, ZL_LINK_DOWN);
    CHECK(!zl_link_tick(&l, 10000));
    CHECK(!zl_link_on_rx(&l, 10000));
    CHECK_EQ(l.state, ZL_LINK_DOWN);
}

static void test_happy_path(void)
{
    zl_link_t l;
    zl_link_init(&l, 1000, 3);
    CHECK(zl_link_start(&l, 0));
    CHECK_EQ(l.state, ZL_LINK_HANDSHAKE);
    CHECK(zl_link_on_rx(&l, 100));
    CHECK_EQ(l.state, ZL_LINK_UP);
    CHECK(!zl_link_on_rx(&l, 1100));
    CHECK(!zl_link_tick(&l, 1500));
    CHECK_EQ(l.state, ZL_LINK_UP);
}

static void test_degrade_and_recover(void)
{
    zl_link_t l;
    zl_link_init(&l, 1000, 3);
    (void)zl_link_start(&l, 0);
    (void)zl_link_on_rx(&l, 0);
    CHECK(!zl_link_tick(&l, 999));
    CHECK(zl_link_tick(&l, 1000)); /* first missed period */
    CHECK_EQ(l.state, ZL_LINK_DEGRADED);
    CHECK_EQ(l.consecutive_miss, 1u);
    CHECK(!zl_link_tick(&l, 2000)); /* second miss: still degraded */
    CHECK_EQ(l.state, ZL_LINK_DEGRADED);
    CHECK(zl_link_on_rx(&l, 2100));
    CHECK_EQ(l.state, ZL_LINK_UP);
    CHECK_EQ(l.consecutive_miss, 0u);
    CHECK_EQ(l.total_miss, 2u);
}

static void test_lost_and_rehandshake(void)
{
    zl_link_t l;
    zl_link_init(&l, 1000, 3);
    (void)zl_link_start(&l, 0);
    (void)zl_link_on_rx(&l, 0);
    CHECK(zl_link_tick(&l, 3000)); /* jumped three periods in one tick */
    CHECK_EQ(l.state, ZL_LINK_LOST);
    CHECK(zl_link_on_rx(&l, 3500)); /* peer is back: must re-handshake */
    CHECK_EQ(l.state, ZL_LINK_HANDSHAKE);
    CHECK(zl_link_on_rx(&l, 3600));
    CHECK_EQ(l.state, ZL_LINK_UP);
}

static void test_handshake_timeout(void)
{
    zl_link_t l;
    zl_link_init(&l, 1000, 2);
    (void)zl_link_start(&l, 0);
    CHECK(!zl_link_tick(&l, 1000));
    CHECK_EQ(l.state, ZL_LINK_HANDSHAKE);
    CHECK(zl_link_tick(&l, 2000));
    CHECK_EQ(l.state, ZL_LINK_LOST);
}

static void test_seq_gaps_and_boot(void)
{
    zl_link_t l;
    zl_link_init(&l, 1000, 3);
    (void)zl_link_start(&l, 0);
    zl_link_note_seq(&l, 10);
    zl_link_note_seq(&l, 11);
    CHECK_EQ(l.seq_gaps, 0u);
    zl_link_note_seq(&l, 14);
    CHECK_EQ(l.seq_gaps, 1u);
    zl_link_note_seq(&l, 0xFFFFFFFFu);
    zl_link_note_seq(&l, 0); /* wrap is not a gap */
    CHECK_EQ(l.seq_gaps, 2u);
    CHECK(!zl_link_note_boot(&l, 5));
    CHECK(!zl_link_note_boot(&l, 5));
    CHECK(zl_link_note_boot(&l, 6));
    CHECK_EQ(l.peer_restarts, 1u);
}

static void test_goodbye_stop_reconfigure(void)
{
    zl_link_t l;
    zl_link_init(&l, 1000, 3);
    (void)zl_link_start(&l, 0);
    (void)zl_link_on_rx(&l, 0);
    CHECK(zl_link_on_goodbye(&l, 10));
    CHECK_EQ(l.state, ZL_LINK_HANDSHAKE);
    (void)zl_link_on_rx(&l, 20);
    zl_link_reconfigure(&l, 20, 200, 2);
    CHECK(zl_link_tick(&l, 20 + 400));
    CHECK_EQ(l.state, ZL_LINK_LOST);
    CHECK(zl_link_stop(&l));
    CHECK_EQ(l.state, ZL_LINK_DOWN);
}

void run_link_tests(void)
{
    RUN(test_down_is_inert);
    RUN(test_happy_path);
    RUN(test_degrade_and_recover);
    RUN(test_lost_and_rehandshake);
    RUN(test_handshake_timeout);
    RUN(test_seq_gaps_and_boot);
    RUN(test_goodbye_stop_reconfigure);
}
