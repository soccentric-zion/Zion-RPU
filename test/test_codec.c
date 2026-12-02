/**
 * @file test_codec.c
 * @brief Codec round-trip, malformed-input and fuzz-lite tests.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#include <stdlib.h>

#include "harness.h"
#include "zion/rpu/zl_codec.h"

static zl_codec_t *C;

static int rt(const zl_msg_t *in, zl_msg_t *out)
{
    uint8_t buf[ZL_MAX_WIRE_BYTES];
    int n = zl_encode(C, in, buf, sizeof(buf));
    if (n <= 0) {
        return n;
    }
    return zl_decode(buf, (size_t)n, out);
}

static void test_heartbeat(void)
{
    zl_msg_t a, b;
    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_HEARTBEAT;
    a.msg_id = 77;
    a.ts_ms = 123456789012ull;
    a.u.heartbeat.seq = 0xFFFFFFFEu;
    a.u.heartbeat.uptime_ms = 99u;
    a.u.heartbeat.peer_state = ZL_LINK_DEGRADED;
    a.u.heartbeat.peer_last_seq = 5;
    a.u.heartbeat.load_pct = 42;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.type, ZL_MSG_HEARTBEAT);
    CHECK_EQ(b.msg_id, 77u);
    CHECK_EQ(b.ts_ms, 123456789012ull);
    CHECK_EQ(b.u.heartbeat.seq, 0xFFFFFFFEu);
    CHECK_EQ(b.u.heartbeat.peer_state, ZL_LINK_DEGRADED);
    CHECK_EQ(b.u.heartbeat.load_pct, 42u);
}

static void test_hello(void)
{
    zl_msg_t a, b;
    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_HELLO;
    a.u.hello.role = ZL_ROLE_RPU;
    a.u.hello.proto_version = ZL_PROTO_VERSION;
    a.u.hello.fw_version.major = 1;
    a.u.hello.fw_version.minor = 2;
    a.u.hello.fw_version.patch = 3;
    (void)snprintf(a.u.hello.build, sizeof(a.u.hello.build), "abc1234");
    a.u.hello.capabilities = ZL_CAP_IO_SAMPLING | ZL_CAP_STATUS;
    a.u.hello.boot_id = 0xCAFEBABEu;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.hello.role, ZL_ROLE_RPU);
    CHECK_EQ(b.u.hello.fw_version.minor, 2u);
    CHECK_STR(b.u.hello.build, "abc1234");
    CHECK_EQ(b.u.hello.boot_id, 0xCAFEBABEu);
    CHECK_EQ(b.u.hello.capabilities, a.u.hello.capabilities);
}

static void test_small_messages(void)
{
    zl_msg_t a, b;
    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_HELLO_ACK;
    a.u.hello_ack.accepted = true;
    a.u.hello_ack.role = ZL_ROLE_APU;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK(b.u.hello_ack.accepted);

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_SET_OUTPUT;
    a.u.set_output.mask = 0xF0;
    a.u.set_output.value = 0x50;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.set_output.mask, 0xF0u);
    CHECK_EQ(b.u.set_output.value, 0x50u);

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_SET_CONFIG;
    a.u.set_config.heartbeat_period_ms = 500;
    a.u.set_config.miss_threshold = 4;
    a.u.set_config.io_period_us = 250;
    a.u.set_config.io_report_period_ms = 20;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.set_config.io_period_us, 250u);

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_GET_STATUS;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.type, ZL_MSG_GET_STATUS);

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_ACK;
    a.u.ack.ref_id = 9;
    a.u.ack.result = ZL_RES_NOT_PERMITTED;
    (void)snprintf(a.u.ack.detail, sizeof(a.u.ack.detail), "nope");
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.ack.result, ZL_RES_NOT_PERMITTED);
    CHECK_STR(b.u.ack.detail, "nope");

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_LOG;
    a.u.log.severity = ZL_SEV_ERROR;
    (void)snprintf(a.u.log.text, sizeof(a.u.log.text), "boom");
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.log.severity, ZL_SEV_ERROR);

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_GOODBYE;
    (void)snprintf(a.u.goodbye.reason, sizeof(a.u.goodbye.reason), "bye");
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_STR(b.u.goodbye.reason, "bye");

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_IO_SAMPLE;
    a.u.io_sample.ts_us = 1234567890123ull;
    a.u.io_sample.inputs = 0xA5;
    a.u.io_sample.edges = 0x1;
    a.u.io_sample.sample_seq = 31;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.io_sample.ts_us, 1234567890123ull);
}

static void test_status_with_tasks(void)
{
    zl_msg_t a, b;
    uint8_t i;
    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_STATUS;
    a.u.status.role = ZL_ROLE_RPU;
    a.u.status.state = ZL_LINK_UP;
    a.u.status.faults = 2;
    a.u.status.n_tasks = ZL_TASKS_MAX;
    for (i = 0; i < ZL_TASKS_MAX; i++) {
        (void)snprintf(a.u.status.tasks[i].name, sizeof(a.u.status.tasks[i].name), "task%u", (unsigned)i);
        a.u.status.tasks[i].stack_hwm_words = 100u + i;
        a.u.status.tasks[i].runtime_pct = (uint8_t)(i * 10u);
    }
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.status.n_tasks, ZL_TASKS_MAX);
    CHECK_STR(b.u.status.tasks[3].name, "task3");
    CHECK_EQ(b.u.status.tasks[5].stack_hwm_words, 105u);
    CHECK_EQ(b.u.status.faults, 2u);

    a.u.status.n_tasks = ZL_TASKS_MAX + 1u;
    CHECK_EQ(zl_encode(C, &a, (uint8_t[ZL_MAX_WIRE_BYTES]){0}, ZL_MAX_WIRE_BYTES), ZL_ERR_RANGE);
}

static void test_status_without_tasks(void)
{
    zl_msg_t a, b;
    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_STATUS;
    a.u.status.role = ZL_ROLE_RPU;
    a.u.status.uptime_ms = 5;
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(b.u.status.n_tasks, 0u);
    CHECK_EQ(b.u.status.uptime_ms, 5u);
}

static void test_misaligned_input(void)
{
    zl_msg_t a, b;
    uint8_t raw[ZL_MAX_WIRE_BYTES + 16];
    uint8_t *p = raw + 1; /* deliberately odd address */
    int n;
    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_HEARTBEAT;
    a.u.heartbeat.seq = 3;
    n = zl_encode(C, &a, p, ZL_MAX_WIRE_BYTES);
    CHECK(n > 0);
    CHECK_EQ(zl_decode(p, (size_t)n, &b), ZL_OK);
    CHECK_EQ(b.u.heartbeat.seq, 3u);
}

static void test_string_truncation(void)
{
    zl_msg_t a, b;
    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_LOG;
    memset(a.u.log.text, 'x', sizeof(a.u.log.text) - 1u);
    CHECK_EQ(rt(&a, &b), ZL_OK);
    CHECK_EQ(strlen(b.u.log.text), sizeof(b.u.log.text) - 1u);
}

static void test_encode_errors(void)
{
    zl_msg_t a;
    uint8_t buf[ZL_MAX_WIRE_BYTES];
    memset(&a, 0, sizeof(a));
    CHECK_EQ(zl_encode(C, &a, buf, sizeof(buf)), ZL_ERR_NO_PAYLOAD);
    a.type = ZL_MSG_HEARTBEAT;
    CHECK_EQ(zl_encode(C, &a, buf, 8), ZL_ERR_TOO_BIG);
    CHECK_EQ(zl_encode(NULL, &a, buf, sizeof(buf)), ZL_ERR_ARG);
    CHECK_EQ(zl_encode(C, &a, NULL, sizeof(buf)), ZL_ERR_ARG);
}

static void test_decode_rejects_garbage(void)
{
    zl_msg_t m;
    uint8_t z[64];
    uint8_t buf[ZL_MAX_WIRE_BYTES];
    zl_msg_t a;
    int n, i;

    CHECK_EQ(zl_decode(NULL, 10, &m), ZL_ERR_ARG);
    CHECK_EQ(zl_decode(z, 0, &m), ZL_ERR_ARG);
    memset(z, 0, sizeof(z));
    CHECK(zl_decode(z, sizeof(z), &m) != ZL_OK);
    memset(z, 0xFF, sizeof(z));
    CHECK(zl_decode(z, sizeof(z), &m) != ZL_OK);
    CHECK_EQ(zl_decode(buf, ZL_MAX_WIRE_BYTES + 1u, &m), ZL_ERR_TOO_BIG);

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_HEARTBEAT;
    n = zl_encode(C, &a, buf, sizeof(buf));
    CHECK(n > 0);
    for (i = 0; i < n; i++) { /* every truncation must be rejected, never crash */
        CHECK(zl_decode(buf, (size_t)i, &m) != ZL_OK);
    }
    buf[4] ^= 0xFFu; /* corrupt the file identifier */
    CHECK_EQ(zl_decode(buf, (size_t)n, &m), ZL_ERR_VERIFY);
}

static uint32_t rng_state = 0x12345678u;
static uint32_t rnd(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

/* Fuzz-lite: random bit flips and random buffers must never crash or hang the decoder. */
static void test_fuzz_lite(void)
{
    zl_msg_t a, m;
    uint8_t buf[ZL_MAX_WIRE_BYTES];
    uint8_t mut[ZL_MAX_WIRE_BYTES];
    int n, iter, accepted = 0;

    memset(&a, 0, sizeof(a));
    a.type = ZL_MSG_STATUS;
    a.u.status.n_tasks = 3;
    (void)snprintf(a.u.status.tasks[0].name, ZL_TASKNAME_MAX, "alpha");
    n = zl_encode(C, &a, buf, sizeof(buf));
    CHECK(n > 0);
    for (iter = 0; iter < 20000; iter++) {
        int flips = 1 + (int)(rnd() % 4u);
        size_t len = (size_t)n;
        memcpy(mut, buf, len);
        while (flips-- > 0) {
            mut[rnd() % len] ^= (uint8_t)(1u << (rnd() % 8u));
        }
        if (zl_decode(mut, len, &m) == ZL_OK) {
            accepted++;
        }
    }
    for (iter = 0; iter < 5000; iter++) {
        size_t len = 1u + (rnd() % ZL_MAX_WIRE_BYTES);
        size_t k;
        for (k = 0; k < len; k++) {
            mut[k] = (uint8_t)rnd();
        }
        (void)zl_decode(mut, len, &m);
    }
    (void)accepted; /* many flips land in padding/values and stay valid; only crashes matter */
    CHECK(1);
}

void run_codec_tests(void)
{
    C = zl_codec_create();
    CHECK(C != NULL);
    zl_codec_warmup(C);
    RUN(test_heartbeat);
    RUN(test_hello);
    RUN(test_small_messages);
    RUN(test_status_with_tasks);
    RUN(test_status_without_tasks);
    RUN(test_misaligned_input);
    RUN(test_string_truncation);
    RUN(test_encode_errors);
    RUN(test_decode_rejects_garbage);
    RUN(test_fuzz_lite);
    zl_codec_destroy(C);
}
