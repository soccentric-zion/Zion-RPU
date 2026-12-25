/**
 * @file test_ipc.c
 * @brief Tests for the shared IPC framing, shared ring and benchmark server.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#include <string.h>

#include "harness.h"
#include "zion/rpu/zp_server.h"

static uint8_t g_sent[64][ZP_HDR_SIZE + ZP_MAX_PAYLOAD];
static uint32_t g_sent_len[64];
static uint32_t g_sent_count;
static zp_shm_t g_shm;
static int g_map_calls;
static uint64_t g_now;

static uint64_t f_now(void *c)
{
    (void)c;
    g_now += 10u;
    return g_now;
}

static int f_send(void *c, const uint8_t *b, size_t n)
{
    (void)c;
    if (g_sent_count >= 64u || n > sizeof(g_sent[0]))
        return -1;
    memcpy(g_sent[g_sent_count], b, n);
    g_sent_len[g_sent_count] = (uint32_t)n;
    g_sent_count++;
    return 0;
}

static int f_recv(void *c, uint8_t *b, size_t cap)
{
    (void)c;
    (void)b;
    (void)cap;
    return 0;
}

static int f_map(void *c, uint32_t method, size_t size, void **out)
{
    (void)c;
    (void)method;
    if (size > sizeof(g_shm))
        return -1;
    memset(&g_shm, 0, sizeof(g_shm));
    g_map_calls++;
    *out = &g_shm;
    return 0;
}

static void f_unmap(void *c, uint32_t method, void *ptr, size_t size)
{
    (void)c;
    (void)method;
    (void)ptr;
    (void)size;
}

static void f_caps(void *c, uint32_t method, zp_method_caps_t *out)
{
    (void)c;
    memset(out, 0, sizeof(*out));
    if (method == ZP_METHOD_RPMSG) {
        out->available = true;
        out->max_payload = 468u;
    } else if (method == ZP_METHOD_DDR) {
        out->available = true;
        out->max_payload = ZP_MAX_PAYLOAD;
        out->flags = ZP_FLAG_POLLED;
    } else if (method == ZP_METHOD_BRAM) {
        out->available = false;
        (void)snprintf(out->reason, sizeof(out->reason), "PL BRAM not present in Zion reference design");
    } else {
        out->available = false;
        (void)snprintf(out->reason, sizeof(out->reason), "unavailable in test");
    }
}

static void inject_ctl(zp_server_t *s, uint8_t type, uint32_t seq, uint32_t session, const void *payload, uint32_t len)
{
    uint8_t buf[ZP_HDR_SIZE + ZP_MAX_PAYLOAD];
    int n = zp_frame_encode(type, 0u, 0u, seq, session, payload, len, buf, sizeof(buf));
    CHECK(n > 0);
    zp_server_handle_control(s, buf, (size_t)n);
}

static void test_ipc_framing(void)
{
    uint8_t buf[128];
    zp_hdr_t h;
    const uint8_t *p = NULL;
    const uint8_t payload[5] = {1, 2, 3, 4, 5};
    int n = zp_frame_encode(ZP_MSG_DATA, ZP_METHOD_DDR, ZP_FLAG_POLLED, 7u, 99u, payload, 5u, buf, sizeof(buf));
    CHECK_EQ(n, (int)(ZP_HDR_SIZE + 5u));
    CHECK_EQ(zp_frame_decode(buf, (size_t)n, &h, &p), ZP_OK);
    CHECK_EQ(h.type, ZP_MSG_DATA);
    CHECK_EQ(h.method, ZP_METHOD_DDR);
    CHECK_EQ(h.seq, 7u);
    CHECK_EQ(h.session, 99u);
    CHECK_EQ(h.len, 5u);
    CHECK(p != NULL && memcmp(p, payload, 5) == 0);
    buf[ZP_HDR_SIZE + 2] ^= 0x40u;
    CHECK_EQ(zp_frame_decode(buf, (size_t)n, &h, &p), ZP_ERR_CRC);
    CHECK_EQ(zp_frame_decode(buf, (size_t)(ZP_HDR_SIZE - 1u), &h, &p), ZP_ERR_BOUNDS);
    n = zp_frame_encode(ZP_MSG_DATA, 0, 0, 0, 0, payload, ZP_MAX_PAYLOAD + 1u, buf, sizeof(buf));
    CHECK_EQ(n, ZP_ERR_BOUNDS);
    CHECK_STR(zp_method_name(ZP_METHOD_AXI_MAILBOX), "axi-mailbox");
    CHECK_EQ(zp_method_count(), 12u);
}

static void test_ipc_ring(void)
{
    zp_shm_t shm;
    uint8_t frame[8] = {9, 8, 7, 6, 5, 4, 3, 2};
    uint8_t out[8];
    uint32_t i;
    zp_shm_init(&shm, ZP_METHOD_DDR);
    CHECK_EQ(shm.magic, ZP_SHM_MAGIC);
    CHECK_EQ(zp_shm_pop(&shm, 0, out, sizeof(out)), 0);
    for (i = 0; i < ZP_SHM_SLOTS; ++i) {
        CHECK_EQ(zp_shm_push(&shm, 0, frame, sizeof(frame)), 0);
    }
    CHECK_EQ(zp_shm_push(&shm, 0, frame, sizeof(frame)), -1);
    for (i = 0; i < ZP_SHM_SLOTS; ++i) {
        CHECK_EQ(zp_shm_pop(&shm, 0, out, sizeof(out)), (int)sizeof(frame));
        CHECK_EQ(out[0], frame[0]);
    }
    CHECK_EQ(zp_shm_pop(&shm, 0, out, sizeof(out)), 0);
}

static void test_ipc_server(void)
{
    zp_server_t srv;
    zp_ports_t ports;
    zp_start_t st;
    zp_start_ack_t ack;
    zp_hdr_t h;
    const uint8_t *p = NULL;
    zp_hello_t hello;
    uint8_t data[ZP_HDR_SIZE + 8];
    uint8_t payload[8] = {0};
    uint8_t popbuf[ZP_HDR_SIZE + ZP_MAX_PAYLOAD];
    uint32_t i;

    memset(&ports, 0, sizeof(ports));
    ports.now_us = f_now;
    ports.send = f_send;
    ports.recv = f_recv;
    ports.map_shm = f_map;
    ports.unmap_shm = f_unmap;
    ports.caps = f_caps;
    g_sent_count = 0;
    g_map_calls = 0;
    g_now = 0;
    zp_server_init(&srv, &ports);

    memset(&hello, 0, sizeof(hello));
    inject_ctl(&srv, ZP_MSG_HELLO, 1u, 1u, &hello, sizeof(hello));
    CHECK_EQ(g_sent_count, 1u);
    CHECK_EQ(zp_frame_decode(g_sent[0], g_sent_len[0], &h, &p), ZP_OK);
    CHECK_EQ(h.type, ZP_MSG_HELLO_ACK);

    memset(&st, 0, sizeof(st));
    st.test = ZP_TEST_PING;
    st.method = ZP_METHOD_BRAM;
    st.size = 8;
    st.count = 1;
    st.direction = ZP_DIR_APU2RPU;
    st.timeout_ms = 1000;
    g_sent_count = 0;
    inject_ctl(&srv, ZP_MSG_START, 2u, 7u, &st, sizeof(st));
    CHECK_EQ(g_sent_count, 1u);
    CHECK_EQ(zp_frame_decode(g_sent[0], g_sent_len[0], &h, &p), ZP_OK);
    CHECK_EQ(h.type, ZP_MSG_START_ACK);
    memcpy(&ack, p, sizeof(ack));
    CHECK_EQ(ack.result, ZP_ERR_UNAVAILABLE);
    CHECK(strstr(ack.reason, "PL") != NULL);

    st.method = ZP_METHOD_DDR;
    st.count = 2;
    st.timeout_ms = 100000;
    g_sent_count = 0;
    inject_ctl(&srv, ZP_MSG_START, 3u, 42u, &st, sizeof(st));
    CHECK_EQ(g_sent_count, 1u);
    CHECK_EQ(zp_frame_decode(g_sent[0], g_sent_len[0], &h, &p), ZP_OK);
    memcpy(&ack, p, sizeof(ack));
    CHECK_EQ(ack.result, ZP_OK);
    CHECK_EQ(g_map_calls, 1);

    for (i = 0; i < 2u; ++i) {
        int n = zp_frame_encode(ZP_MSG_DATA, ZP_METHOD_DDR, 0u, i, 42u, payload, sizeof(payload), data, sizeof(data));
        CHECK(n > 0);
        CHECK_EQ(zp_shm_push(&g_shm, 0, data, (uint32_t)n), 0);
        zp_server_poll(&srv);
        n = zp_shm_pop(&g_shm, 1, popbuf, sizeof(popbuf));
        CHECK(n > 0);
        if (n > 0) {
            CHECK_EQ(zp_frame_decode(popbuf, (size_t)n, &h, &p), ZP_OK);
            CHECK_EQ(h.type, ZP_MSG_DATA_ACK);
            CHECK_EQ(h.seq, i);
        }
    }
    g_sent_count = 0;
    inject_ctl(&srv, ZP_MSG_END, 4u, 42u, NULL, 0u);
    CHECK(g_sent_count >= 2u);
    CHECK_EQ(zp_frame_decode(g_sent[g_sent_count - 1u], g_sent_len[g_sent_count - 1u], &h, &p), ZP_OK);
    CHECK_EQ(h.type, ZP_MSG_RESULT);
    {
        zp_result_t r;
        memcpy(&r, p, sizeof(r));
        CHECK_EQ(r.last_result, ZP_OK);
        CHECK_EQ(r.sent, 2u);
        CHECK_EQ(r.received, 2u);
        CHECK_EQ(r.corrupted, 0u);
    }
    CHECK(!srv.active);
}

void run_ipc_tests(void)
{
    RUN(test_ipc_framing);
    RUN(test_ipc_ring);
    RUN(test_ipc_server);
}
