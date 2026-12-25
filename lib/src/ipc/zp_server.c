/**
 * @file zp_server.c
 * @brief Portable IPC benchmark server state machine (control + data methods).
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#include "zion/rpu/zp_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TX_WINDOW 16u

static uint64_t now_us(zp_server_t *s)
{
    return (s->ports.now_us != NULL) ? s->ports.now_us(s->ports.ctx) : 0u;
}

static void log_msg(zp_server_t *s, const char *msg)
{
    if (s->ports.log != NULL) {
        s->ports.log(s->ports.ctx, 1, msg);
    }
}

void zp_server_method_caps(zp_server_t *s, uint32_t method, zp_method_caps_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s->ports.caps != NULL) {
        s->ports.caps(s->ports.ctx, method, out);
        return;
    }
    {
        const zp_method_ops_t *ops = zp_method_find(method);
        if (ops != NULL && ops->caps != NULL) {
            ops->caps(s, out);
        } else {
            zp_unavailable_caps("unknown method", out);
        }
    }
}

static int send_ctl(zp_server_t *s, uint8_t type, uint16_t flags, uint32_t seq, uint32_t session, const void *payload,
                    uint32_t len)
{
    int n =
        zp_frame_encode(type, (uint16_t)s->method_id, flags, seq, session, payload, len, s->txbuf, sizeof(s->txbuf));
    if (n < 0) {
        return n;
    }
    return (s->ports.send(s->ports.ctx, s->txbuf, (size_t)n) == 0) ? ZP_OK : ZP_ERR_IO;
}

static int send_data(zp_server_t *s, uint8_t type, uint32_t seq, uint32_t session, const uint8_t *payload, uint32_t len)
{
    int n;
    if (s->method == NULL) {
        return ZP_ERR_STATE;
    }
    n = zp_frame_encode(type, (uint16_t)s->method_id, (uint16_t)s->start_flags, seq, session, payload, len, s->txbuf,
                        sizeof(s->txbuf));
    if (n < 0) {
        return n;
    }
    return s->method->send(s, s->txbuf, (uint32_t)n);
}

static void reset_stats(zp_server_t *s)
{
    uint32_t i;
    s->tx_seq = 0u;
    s->tx_sent = 0u;
    s->tx_acked = 0u;
    s->rx_count = 0u;
    s->lost = 0u;
    s->corrupted = 0u;
    s->timeouts = 0u;
    s->bytes = 0u;
    s->lat_count = 0u;
    s->lat_sum = 0u;
    s->lat_min = 0u;
    s->lat_max = 0u;
    for (i = 0; i < 1024u; ++i) {
        s->tx_ts[i] = 0u;
        s->ack_flags[i] = 0u;
    }
}

static void record_latency(zp_server_t *s, uint64_t us)
{
    if (s->lat_count == 0u || us < s->lat_min) {
        s->lat_min = us;
    }
    if (us > s->lat_max) {
        s->lat_max = us;
    }
    s->lat_sum += us;
    if (s->lat_count < (uint32_t)(sizeof(s->lat) / sizeof(s->lat[0]))) {
        s->lat[s->lat_count++] = (uint32_t)us;
    }
}

static int cmp_u32(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a;
    const uint32_t y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

static void fill_result(zp_server_t *s, zp_result_t *r, int32_t result)
{
    memset(r, 0, sizeof(*r));
    r->sent = (s->direction == ZP_DIR_RPU2APU) ? s->tx_sent : s->rx_count;
    r->received = (s->direction == ZP_DIR_RPU2APU) ? s->tx_acked : s->rx_count;
    r->lost = s->lost;
    r->corrupted = s->corrupted;
    r->timeouts = s->timeouts;
    r->last_result = result;
    r->bytes = s->bytes;
    r->duration_us = now_us(s) - s->start_us;
    if (s->lat_count != 0u) {
        uint32_t idx;
        if (s->lat_count > 1u) {
            qsort(s->lat, s->lat_count, sizeof(s->lat[0]), cmp_u32);
        }
        idx = (s->lat_count * 99u + 99u) / 100u;
        if (idx == 0u) {
            idx = 1u;
        }
        if (idx > s->lat_count) {
            idx = s->lat_count;
        }
        r->min_us = s->lat_min;
        r->max_us = s->lat_max;
        r->avg_us = s->lat_sum / s->lat_count;
        r->p99_us = s->lat[idx - 1u];
    }
}

static void close_active(zp_server_t *s)
{
    if (s->active && s->method != NULL && s->method->close != NULL) {
        s->method->close(s);
    }
    s->active = false;
    s->method = NULL;
}

static void finish_session(zp_server_t *s, int32_t result, bool send_result)
{
    zp_result_t r;
    fill_result(s, &r, result);
    if (send_result) {
        uint8_t end_ack = 0u;
        (void)send_ctl(s, ZP_MSG_END_ACK, 0u, 0u, s->session, &end_ack, 0u);
        (void)send_ctl(s, ZP_MSG_RESULT, 0u, 0u, s->session, &r, (uint32_t)sizeof(r));
    }
    close_active(s);
}

static void pump_tx(zp_server_t *s)
{
    uint8_t payload[ZP_MAX_PAYLOAD];
    while (s->active && s->direction == ZP_DIR_RPU2APU && s->tx_sent < s->count &&
           (s->tx_sent - s->tx_acked) < TX_WINDOW) {
        uint32_t i;
        const uint32_t seq = s->tx_sent;
        const uint32_t len = s->size;
        for (i = 0; i < len; ++i) {
            payload[i] = (uint8_t)((seq * 31u + i) & 0xFFu);
        }
        if (send_data(s, ZP_MSG_DATA, seq, s->session, payload, len) != ZP_OK) {
            break;
        }
        s->tx_ts[seq % 1024u] = now_us(s);
        s->ack_flags[seq % 1024u] = 0u;
        s->tx_sent++;
        s->bytes += len;
        s->phase_start_us = now_us(s);
    }
}

static void start_tx_phase(zp_server_t *s)
{
    s->tx_seq = 0u;
    s->tx_sent = 0u;
    s->tx_acked = 0u;
    s->lat_count = 0u;
    s->lat_sum = 0u;
    s->lat_min = 0u;
    s->lat_max = 0u;
    s->phase_start_us = now_us(s);
    pump_tx(s);
}

static void handle_data_ack(zp_server_t *s, const zp_hdr_t *h)
{
    const uint32_t seq = h->seq;
    if (s->direction != ZP_DIR_RPU2APU || !s->active) {
        return;
    }
    if (seq >= s->tx_sent) {
        s->lost++;
        return;
    }
    if (s->ack_flags[seq % 1024u] == 0u) {
        uint64_t ts = s->tx_ts[seq % 1024u];
        uint64_t t = now_us(s);
        s->ack_flags[seq % 1024u] = 1u;
        s->tx_acked++;
        if (t >= ts) {
            record_latency(s, t - ts);
        }
        s->phase_start_us = t;
    }
    if (s->tx_acked >= s->count) {
        finish_session(s, ZP_OK, true);
    }
}

static void handle_data_frame(zp_server_t *s, const uint8_t *buf, size_t len)
{
    zp_hdr_t h;
    const uint8_t *payload = NULL;
    int rc = zp_frame_decode(buf, len, &h, &payload);
    if (rc != ZP_OK) {
        if (s->active) {
            s->corrupted++;
        }
        return;
    }
    if (!s->active || h.session != s->session) {
        return;
    }
    if (h.type == ZP_MSG_DATA_ACK) {
        handle_data_ack(s, &h);
        return;
    }
    if (h.type != ZP_MSG_DATA) {
        return;
    }
    if (h.method != s->method_id) {
        s->corrupted++;
        return;
    }
    if (h.seq > s->rx_count) {
        s->lost += h.seq - s->rx_count;
    }
    s->rx_count = h.seq + 1u;
    s->bytes += h.len;
    s->phase_start_us = now_us(s);
    (void)send_data(s, ZP_MSG_DATA_ACK, h.seq, s->session, payload, h.len);
}

static void handle_start(zp_server_t *s, const zp_hdr_t *h, const uint8_t *payload)
{
    zp_start_t st;
    zp_start_ack_t ack;
    zp_method_caps_t caps;
    const zp_method_ops_t *ops;
    int rc;

    memset(&ack, 0, sizeof(ack));
    if (h->len != sizeof(st)) {
        ack.result = ZP_ERR_ARG;
        (void)snprintf(ack.reason, sizeof(ack.reason), "bad START payload size");
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    memcpy(&st, payload, sizeof(st));
    if (s->active) {
        ack.result = ZP_ERR_BUSY;
        (void)snprintf(ack.reason, sizeof(ack.reason), "a session is already active");
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    if (st.direction != ZP_DIR_APU2RPU && st.direction != ZP_DIR_RPU2APU) {
        ack.result = ZP_ERR_ARG;
        (void)snprintf(ack.reason, sizeof(ack.reason), "direction must be apu2rpu or rpu2apu");
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    if (st.size > ZP_MAX_PAYLOAD || st.count == 0u || st.count > 1000000u || st.timeout_ms == 0u) {
        ack.result = ZP_ERR_BOUNDS;
        (void)snprintf(ack.reason, sizeof(ack.reason), "size/count/timeout out of range");
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    ops = zp_method_find(st.method);
    if (ops == NULL) {
        ack.result = ZP_ERR_UNAVAILABLE;
        (void)snprintf(ack.reason, sizeof(ack.reason), "unknown method %u", (unsigned)st.method);
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    memset(&caps, 0, sizeof(caps));
    zp_server_method_caps(s, st.method, &caps);
    if (!caps.available) {
        ack.result = ZP_ERR_UNAVAILABLE;
        (void)snprintf(ack.reason, sizeof(ack.reason), "%s", caps.reason[0] ? caps.reason : "method unavailable");
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    if (st.size > caps.max_payload) {
        ack.result = ZP_ERR_BOUNDS;
        (void)snprintf(ack.reason, sizeof(ack.reason), "size %u exceeds method max %u", (unsigned)st.size,
                       (unsigned)caps.max_payload);
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    rc = (ops->open != NULL) ? ops->open(s, st.method) : ZP_OK;
    if (rc != ZP_OK) {
        ack.result = rc;
        (void)snprintf(ack.reason, sizeof(ack.reason), "method open failed (%s)", zp_result_name(rc));
        (void)send_ctl(s, ZP_MSG_START_ACK, 0u, h->seq, h->session, &ack, (uint32_t)sizeof(ack));
        return;
    }
    s->active = true;
    s->method = ops;
    s->method_id = st.method;
    s->test = st.test;
    s->size = st.size;
    s->count = st.count;
    s->rate_pps = st.rate_pps;
    s->direction = st.direction;
    s->timeout_ms = st.timeout_ms;
    s->start_flags = st.flags;
    s->session = (h->session != 0u) ? h->session : 1u;
    s->start_us = now_us(s);
    s->phase_start_us = s->start_us;
    reset_stats(s);
    ack.result = ZP_OK;
    ack.max_payload = caps.max_payload;
    ack.reason[0] = '\0';
    (void)send_ctl(s, ZP_MSG_START_ACK, (uint16_t)caps.flags, h->seq, s->session, &ack, (uint32_t)sizeof(ack));
    if (st.direction == ZP_DIR_RPU2APU) {
        start_tx_phase(s);
    }
    log_msg(s, "bench start");
}

static void handle_end(zp_server_t *s, const zp_hdr_t *h)
{
    if (!s->active || h->session != s->session) {
        return;
    }
    if (s->direction == ZP_DIR_APU2RPU) {
        finish_session(s, ZP_OK, true);
    } else {
        /* peer ended early */
        s->timeouts++;
        finish_session(s, ZP_ERR_TIMEOUT, true);
    }
}

void zp_server_handle_control(zp_server_t *s, const uint8_t *buf, size_t len)
{
    zp_hdr_t h;
    const uint8_t *payload = NULL;
    int rc = zp_frame_decode(buf, len, &h, &payload);
    if (rc != ZP_OK) {
        if (s->active) {
            s->corrupted++;
        }
        return;
    }
    switch (h.type) {
    case ZP_MSG_HELLO: {
        zp_hello_t hello;
        memset(&hello, 0, sizeof(hello));
        hello.role = 2u; /* RPU */
        hello.version = ZP_VERSION;
        (void)send_ctl(s, ZP_MSG_HELLO_ACK, 0u, h.seq, h.session, &hello, (uint32_t)sizeof(hello));
        break;
    }
    case ZP_MSG_PING:
        (void)send_ctl(s, ZP_MSG_PONG, 0u, h.seq, h.session, payload, h.len);
        break;
    case ZP_MSG_START:
        handle_start(s, &h, payload);
        break;
    case ZP_MSG_DATA:
    case ZP_MSG_DATA_ACK:
        handle_data_frame(s, buf, len);
        break;
    case ZP_MSG_END:
        handle_end(s, &h);
        break;
    case ZP_MSG_ABORT:
        if (s->active) {
            finish_session(s, ZP_ERR_STATE, false);
        }
        break;
    default:
        break;
    }
}

void zp_server_init(zp_server_t *s, const zp_ports_t *ports)
{
    memset(s, 0, sizeof(*s));
    if (ports != NULL) {
        s->ports = *ports;
    }
}

void zp_server_poll(zp_server_t *s)
{
    uint32_t i;
    for (i = 0; i < 32u; ++i) {
        const int n = (s->ports.recv != NULL) ? s->ports.recv(s->ports.ctx, s->rxbuf, sizeof(s->rxbuf)) : 0;
        if (n <= 0) {
            break;
        }
        zp_server_handle_control(s, s->rxbuf, (size_t)n);
    }
    if (s->active && s->method != NULL && s->method->recv != NULL && s->method_id != ZP_METHOD_RPMSG) {
        for (i = 0; i < 32u && s->active && s->method != NULL; ++i) {
            uint32_t len = 0u;
            const int rc = s->method->recv(s, s->rxbuf, (uint32_t)sizeof(s->rxbuf), &len);
            if (rc == ZP_ERR_CORRUPT) {
                s->corrupted++;
                continue;
            }
            if (rc != ZP_OK || len == 0u) {
                break;
            }
            handle_data_frame(s, s->rxbuf, (size_t)len);
        }
    }
    if (s->active && s->direction == ZP_DIR_RPU2APU) {
        pump_tx(s);
    }
    if (s->active && s->timeout_ms != 0u) {
        const uint64_t t = now_us(s);
        const uint64_t limit = (uint64_t)s->timeout_ms * 1000u;
        if (t > s->phase_start_us && (t - s->phase_start_us) > limit) {
            s->timeouts++;
            finish_session(s, ZP_ERR_TIMEOUT, true);
        }
    }
}
