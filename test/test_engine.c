/**
 * @file test_engine.c
 * @brief Protocol engine tests with fake ports and a scripted peer.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#include "harness.h"
#include "zion/rpu/zl_engine.h"

#define QN 32

typedef struct {
    uint64_t now_us;
    uint8_t rx[QN][ZL_MAX_WIRE_BYTES];
    int rx_len[QN];
    int rx_head, rx_tail;
    zl_msg_t tx[QN]; /* decoded copies of what the engine sent */
    int tx_n;
    uint32_t pins, out_mask, out_val;
    int logs;
    zl_codec_t *peer;
} fake_t;

static uint64_t f_now(void *c)
{
    return ((fake_t *)c)->now_us;
}

static int f_send(void *c, const uint8_t *b, size_t n)
{
    fake_t *f = (fake_t *)c;
    if (f->tx_n >= QN) {
        return -1;
    }
    return zl_decode(b, n, &f->tx[f->tx_n++]) == ZL_OK ? 0 : -1;
}

static int f_recv(void *c, uint8_t *b, size_t cap)
{
    fake_t *f = (fake_t *)c;
    int n;
    if (f->rx_head == f->rx_tail) {
        return 0;
    }
    n = f->rx_len[f->rx_head % QN];
    memcpy(b, f->rx[f->rx_head % QN], (size_t)n < cap ? (size_t)n : cap);
    f->rx_head++;
    return n;
}

static uint32_t f_gpio_read(void *c)
{
    return ((fake_t *)c)->pins;
}
static void f_gpio_write(void *c, uint32_t m, uint32_t v)
{
    fake_t *f = (fake_t *)c;
    f->out_mask = m;
    f->out_val = v;
}
static void f_log(void *c, zl_severity_t s, const char *m)
{
    (void)s;
    (void)m;
    ((fake_t *)c)->logs++;
}

static void inject(fake_t *f, const zl_msg_t *m)
{
    int n = zl_encode(f->peer, m, f->rx[f->rx_tail % QN], ZL_MAX_WIRE_BYTES);
    f->rx_len[f->rx_tail % QN] = n;
    f->rx_tail++;
}

static void inject_raw(fake_t *f, const uint8_t *b, int n)
{
    memcpy(f->rx[f->rx_tail % QN], b, (size_t)n);
    f->rx_len[f->rx_tail % QN] = n;
    f->rx_tail++;
}

static int count_type(const fake_t *f, zl_msg_type_t t)
{
    int i, n = 0;
    for (i = 0; i < f->tx_n; i++) {
        n += (f->tx[i].type == t);
    }
    return n;
}

static const zl_msg_t *last_of(const fake_t *f, zl_msg_type_t t)
{
    int i;
    for (i = f->tx_n - 1; i >= 0; i--) {
        if (f->tx[i].type == t) {
            return &f->tx[i];
        }
    }
    return NULL;
}

static void setup(fake_t *f, zl_engine_t *e)
{
    zl_ports_t p;
    zl_engine_cfg_t c;
    memset(f, 0, sizeof(*f));
    f->peer = zl_codec_create();
    f->now_us = 1000000;
    memset(&p, 0, sizeof(p));
    p.ctx = f;
    p.now_us = f_now;
    p.send = f_send;
    p.recv = f_recv;
    p.gpio_read = f_gpio_read;
    p.gpio_write = f_gpio_write;
    p.log = f_log;
    memset(&c, 0, sizeof(c));
    c.build = "test";
    c.boot_id = 7;
    c.io.input_mask = 0xF;
    c.io.writable_mask = 0xF0;
    c.io.debounce_samples = 1;
    zl_cfg_defaults(&c.cfg);
    CHECK_EQ(zl_engine_init(e, &c, &p), ZL_OK);
}

static void teardown(fake_t *f, zl_engine_t *e)
{
    zl_engine_deinit(e);
    zl_codec_destroy(f->peer);
}

static void advance_ms(fake_t *f, zl_engine_t *e, uint32_t ms)
{
    f->now_us += (uint64_t)ms * 1000u;
    zl_engine_poll(e);
}

static void test_link_up_sends_hello_and_heartbeat(void)
{
    fake_t f;
    zl_engine_t e;
    setup(&f, &e);
    zl_engine_link_up(&e);
    CHECK_EQ(count_type(&f, ZL_MSG_HELLO), 1);
    CHECK_EQ(count_type(&f, ZL_MSG_HEARTBEAT), 1);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_HANDSHAKE);
    CHECK_EQ(last_of(&f, ZL_MSG_HELLO)->u.hello.role, ZL_ROLE_RPU);
    CHECK_EQ(last_of(&f, ZL_MSG_HELLO)->u.hello.boot_id, 7u);
    teardown(&f, &e);
}

static void test_hello_is_resent_until_acked(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t ack;
    setup(&f, &e);
    zl_engine_link_up(&e);
    CHECK_EQ(count_type(&f, ZL_MSG_HELLO), 1);
    advance_ms(&f, &e, 1000);
    CHECK_EQ(count_type(&f, ZL_MSG_HELLO), 2); /* peer was not listening yet: try again */
    advance_ms(&f, &e, 1000);
    CHECK_EQ(count_type(&f, ZL_MSG_HELLO), 3);
    memset(&ack, 0, sizeof(ack));
    ack.type = ZL_MSG_HELLO_ACK;
    ack.u.hello_ack.accepted = true;
    inject(&f, &ack);
    advance_ms(&f, &e, 1);
    advance_ms(&f, &e, 1000);
    CHECK_EQ(count_type(&f, ZL_MSG_HELLO), 3); /* acknowledged: stop re-sending */
    teardown(&f, &e);
}

static void test_periodic_heartbeat(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t hb;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&hb, 0, sizeof(hb));
    hb.type = ZL_MSG_HEARTBEAT;
    inject(&f, &hb);
    advance_ms(&f, &e, 10);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_UP);
    advance_ms(&f, &e, 1000);
    advance_ms(&f, &e, 1000);
    CHECK(count_type(&f, ZL_MSG_HEARTBEAT) >= 3);
    CHECK_EQ(last_of(&f, ZL_MSG_HEARTBEAT)->u.heartbeat.seq, (uint32_t)(count_type(&f, ZL_MSG_HEARTBEAT) - 1));
    teardown(&f, &e);
}

static void test_rx_heartbeats_keep_link_up_then_loss(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t hb;
    int i;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&hb, 0, sizeof(hb));
    hb.type = ZL_MSG_HEARTBEAT;
    for (i = 0; i < 5; i++) {
        hb.u.heartbeat.seq = (uint32_t)i;
        inject(&f, &hb);
        advance_ms(&f, &e, 900);
        CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_UP);
    }
    CHECK_EQ(e.stats.hb_rx, 5u);
    CHECK_EQ(e.link.seq_gaps, 0u);
    advance_ms(&f, &e, 1100); /* peer goes silent */
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_DEGRADED);
    advance_ms(&f, &e, 2100);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_LOST);
    /* we keep sending heartbeats while lost so a recovering peer sees us */
    CHECK(count_type(&f, ZL_MSG_HEARTBEAT) >= 6);
    /* peer returns: engine re-handshakes by sending a fresh Hello */
    f.tx_n = 0;
    inject(&f, &hb);
    advance_ms(&f, &e, 10);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_HANDSHAKE);
    CHECK(count_type(&f, ZL_MSG_HELLO) >= 1);
    teardown(&f, &e);
}

static void test_hello_gets_ack_and_version_check(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t h;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&h, 0, sizeof(h));
    h.type = ZL_MSG_HELLO;
    h.u.hello.role = ZL_ROLE_APU;
    h.u.hello.proto_version = ZL_PROTO_VERSION;
    h.u.hello.boot_id = 100;
    inject(&f, &h);
    advance_ms(&f, &e, 1);
    CHECK(last_of(&f, ZL_MSG_HELLO_ACK) != NULL);
    CHECK(last_of(&f, ZL_MSG_HELLO_ACK)->u.hello_ack.accepted);
    h.u.hello.proto_version = 99;
    h.u.hello.boot_id = 101; /* new boot id => restart noted */
    inject(&f, &h);
    advance_ms(&f, &e, 1);
    CHECK(!last_of(&f, ZL_MSG_HELLO_ACK)->u.hello_ack.accepted);
    CHECK(e.stats.incompatible_peer);
    CHECK_EQ(e.link.peer_restarts, 1u);
    teardown(&f, &e);
}

static void test_get_status_reuses_msg_id(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t g;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&g, 0, sizeof(g));
    g.type = ZL_MSG_GET_STATUS;
    g.msg_id = 4242;
    inject(&f, &g);
    advance_ms(&f, &e, 1);
    CHECK(last_of(&f, ZL_MSG_STATUS) != NULL);
    CHECK_EQ(last_of(&f, ZL_MSG_STATUS)->msg_id, 4242u);
    CHECK_EQ(last_of(&f, ZL_MSG_STATUS)->u.status.role, ZL_ROLE_RPU);
    CHECK_EQ(last_of(&f, ZL_MSG_STATUS)->u.status.miss_threshold, 3u);
    teardown(&f, &e);
}

static void test_set_output_and_permissions(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t s;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&s, 0, sizeof(s));
    s.type = ZL_MSG_SET_OUTPUT;
    s.msg_id = 5;
    s.u.set_output.mask = 0x30;
    s.u.set_output.value = 0x10;
    inject(&f, &s);
    advance_ms(&f, &e, 1);
    CHECK_EQ(last_of(&f, ZL_MSG_ACK)->u.ack.ref_id, 5u);
    CHECK_EQ(last_of(&f, ZL_MSG_ACK)->u.ack.result, ZL_RES_OK);
    zl_engine_io_tick(&e); /* outputs are driven from the I/O task, not the link task */
    CHECK_EQ(f.out_val, 0x10u);

    s.msg_id = 6;
    s.u.set_output.mask = 0x01; /* an input pin */
    inject(&f, &s);
    advance_ms(&f, &e, 1);
    CHECK_EQ(last_of(&f, ZL_MSG_ACK)->u.ack.ref_id, 6u);
    CHECK_EQ(last_of(&f, ZL_MSG_ACK)->u.ack.result, ZL_RES_NOT_PERMITTED);
    teardown(&f, &e);
}

static void test_set_config(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t s;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&s, 0, sizeof(s));
    s.type = ZL_MSG_SET_CONFIG;
    s.msg_id = 8;
    s.u.set_config.heartbeat_period_ms = 200;
    s.u.set_config.io_period_us = 500;
    inject(&f, &s);
    advance_ms(&f, &e, 1);
    CHECK_EQ(last_of(&f, ZL_MSG_ACK)->u.ack.result, ZL_RES_OK);
    CHECK_EQ(e.cfg.heartbeat_period_ms, 200u);
    CHECK_EQ(e.io.period_us, 500u);
    CHECK_EQ(e.link.period_ms, 200u);
    s.msg_id = 9;
    s.u.set_config.heartbeat_period_ms = 1; /* below minimum */
    inject(&f, &s);
    advance_ms(&f, &e, 1);
    CHECK_EQ(last_of(&f, ZL_MSG_ACK)->u.ack.result, ZL_RES_BAD_ARGUMENT);
    CHECK_EQ(e.cfg.heartbeat_period_ms, 200u);
    teardown(&f, &e);
}

static void test_io_edge_reporting(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t hb;
    const zl_msg_t *s;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&hb, 0, sizeof(hb));
    hb.type = ZL_MSG_HEARTBEAT;
    inject(&f, &hb);
    advance_ms(&f, &e, 1);
    CHECK_EQ(count_type(&f, ZL_MSG_IO_SAMPLE), 0);
    f.pins = 0x2;
    zl_engine_io_tick(&e);
    advance_ms(&f, &e, 60); /* past the 50 ms report limiter */
    CHECK_EQ(count_type(&f, ZL_MSG_IO_SAMPLE), 1);
    s = last_of(&f, ZL_MSG_IO_SAMPLE);
    CHECK_EQ(s->u.io_sample.inputs, 0x2u);
    CHECK_EQ(s->u.io_sample.edges, 0x2u);
    advance_ms(&f, &e, 60); /* no new edges: nothing more */
    CHECK_EQ(count_type(&f, ZL_MSG_IO_SAMPLE), 1);
    teardown(&f, &e);
}

static void test_invalid_input_is_counted_not_fatal(void)
{
    fake_t f;
    zl_engine_t e;
    uint8_t junk[40];
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(junk, 0xA5, sizeof(junk));
    inject_raw(&f, junk, (int)sizeof(junk));
    advance_ms(&f, &e, 1);
    CHECK_EQ(e.stats.rx_invalid, 1u);
    CHECK_EQ(e.stats.msgs_rx, 0u);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_HANDSHAKE);
    teardown(&f, &e);
}

static void test_goodbye_and_link_down(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t m;
    setup(&f, &e);
    zl_engine_link_up(&e);
    memset(&m, 0, sizeof(m));
    m.type = ZL_MSG_HEARTBEAT;
    inject(&f, &m);
    advance_ms(&f, &e, 1);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_UP);
    memset(&m, 0, sizeof(m));
    m.type = ZL_MSG_GOODBYE;
    inject(&f, &m);
    advance_ms(&f, &e, 1);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_HANDSHAKE);
    zl_engine_link_down(&e, "test");
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_DOWN);
    CHECK(last_of(&f, ZL_MSG_GOODBYE) != NULL);
    f.tx_n = 0;
    advance_ms(&f, &e, 5000); /* down: no traffic */
    CHECK_EQ(f.tx_n, 0);
    teardown(&f, &e);
}

static void test_goodbye_does_not_transiently_go_up(void)
{
    fake_t f;
    zl_engine_t e;
    zl_msg_t m;
    setup(&f, &e);
    zl_engine_link_up(&e);
    /* Handshake + Goodbye: no Up transition and no duplicate Hello. */
    memset(&m, 0, sizeof(m));
    m.type = ZL_MSG_GOODBYE;
    m.msg_id = 50;
    inject(&f, &m);
    advance_ms(&f, &e, 1);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_HANDSHAKE);
    CHECK_EQ(e.link.transitions, 1u);
    CHECK_EQ(count_type(&f, ZL_MSG_HELLO), 1);
    /* Go Up, then Degraded, then Goodbye: exactly one transition. */
    memset(&m, 0, sizeof(m));
    m.type = ZL_MSG_HEARTBEAT;
    inject(&f, &m);
    advance_ms(&f, &e, 1);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_UP);
    advance_ms(&f, &e, 1100);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_DEGRADED);
    const uint32_t before = e.link.transitions;
    memset(&m, 0, sizeof(m));
    m.type = ZL_MSG_GOODBYE;
    inject(&f, &m);
    advance_ms(&f, &e, 1);
    CHECK_EQ(zl_engine_link_state(&e), ZL_LINK_HANDSHAKE);
    CHECK_EQ(e.link.transitions, before + 1u);
    teardown(&f, &e);
}

void run_engine_tests(void)
{
    RUN(test_link_up_sends_hello_and_heartbeat);
    RUN(test_hello_is_resent_until_acked);
    RUN(test_periodic_heartbeat);
    RUN(test_rx_heartbeats_keep_link_up_then_loss);
    RUN(test_hello_gets_ack_and_version_check);
    RUN(test_get_status_reuses_msg_id);
    RUN(test_set_output_and_permissions);
    RUN(test_set_config);
    RUN(test_io_edge_reporting);
    RUN(test_invalid_input_is_counted_not_fatal);
    RUN(test_goodbye_and_link_down);
    RUN(test_goodbye_does_not_transiently_go_up);
}
