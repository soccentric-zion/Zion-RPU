/**
 * @file zl_engine.c
 * @brief zion-link protocol engine.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#include "zion/rpu/zl_engine.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MS(us) ((us) / 1000u)

/* ---- small helpers ------------------------------------------------------- */

static void lock(zl_engine_t *e)
{
    if (e->ports.lock != NULL) {
        e->ports.lock(e->ports.ctx);
    }
}

static void unlock(zl_engine_t *e)
{
    if (e->ports.unlock != NULL) {
        e->ports.unlock(e->ports.ctx);
    }
}

static uint64_t now_ms(zl_engine_t *e)
{
    return MS(e->ports.now_us(e->ports.ctx));
}

static void logf_(zl_engine_t *e, zl_severity_t sev, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

static void logf_(zl_engine_t *e, zl_severity_t sev, const char *fmt, ...)
{
    char line[96];
    va_list ap;
    if (e->ports.log == NULL) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    e->ports.log(e->ports.ctx, sev, line);
}

static int send_msg(zl_engine_t *e, const zl_msg_t *m)
{
    int n = zl_encode(e->codec, m, e->txbuf, sizeof(e->txbuf));
    if (n < 0) {
        e->stats.tx_errors++;
        logf_(e, ZL_SEV_ERROR, "encode %s failed: %s", zl_msg_type_name(m->type), zl_err_name(n));
        return n;
    }
    if (e->ports.send(e->ports.ctx, e->txbuf, (size_t)n) != 0) {
        e->stats.tx_errors++;
        return ZL_ERR_ENCODE;
    }
    e->stats.msgs_tx++;
    return ZL_OK;
}

static void prep(zl_engine_t *e, zl_msg_t *m, zl_msg_type_t t)
{
    memset(m, 0, sizeof(*m));
    m->type = t;
    m->msg_id = e->next_msg_id++;
    m->ts_ms = now_ms(e);
}

static void send_hello(zl_engine_t *e)
{
    zl_msg_t m;
    prep(e, &m, ZL_MSG_HELLO);
    m.u.hello.role = ZL_ROLE_RPU;
    m.u.hello.proto_version = ZL_PROTO_VERSION;
    m.u.hello.fw_version = e->ecfg.fw_version;
    if (e->ecfg.build != NULL) {
        (void)snprintf(m.u.hello.build, sizeof(m.u.hello.build), "%s", e->ecfg.build);
    }
    m.u.hello.capabilities = e->ecfg.capabilities;
    m.u.hello.boot_id = e->ecfg.boot_id;
    (void)send_msg(e, &m);
}

static void send_heartbeat(zl_engine_t *e)
{
    zl_msg_t m;
    prep(e, &m, ZL_MSG_HEARTBEAT);
    m.u.heartbeat.seq = e->hb_seq++;
    m.u.heartbeat.uptime_ms = m.ts_ms;
    m.u.heartbeat.peer_state = e->link.state;
    m.u.heartbeat.peer_last_seq = e->link.peer_last_seq;
    m.u.heartbeat.load_pct = (e->ports.load_pct != NULL) ? e->ports.load_pct(e->ports.ctx) : 0u;
    if (send_msg(e, &m) == ZL_OK) {
        e->stats.hb_tx++;
    }
}

static void send_ack(zl_engine_t *e, uint32_t ref_id, zl_result_t res, const char *detail)
{
    zl_msg_t m;
    prep(e, &m, ZL_MSG_ACK);
    m.u.ack.ref_id = ref_id;
    m.u.ack.result = res;
    if (detail != NULL) {
        (void)snprintf(m.u.ack.detail, sizeof(m.u.ack.detail), "%s", detail);
    }
    (void)send_msg(e, &m);
}

static void send_io_sample(zl_engine_t *e, uint64_t now_us)
{
    zl_msg_t m;
    prep(e, &m, ZL_MSG_IO_SAMPLE);
    lock(e);
    zl_io_make_sample(&e->io, now_us, &m.u.io_sample);
    unlock(e);
    (void)send_msg(e, &m);
}

/* ---- status -------------------------------------------------------------- */

void zl_engine_fill_status(zl_engine_t *e, zl_status_t *s)
{
    memset(s, 0, sizeof(*s));
    s->role = ZL_ROLE_RPU;
    s->uptime_ms = now_ms(e);
    s->state = e->link.state;
    s->heartbeats_tx = e->stats.hb_tx;
    s->heartbeats_rx = e->stats.hb_rx;
    s->heartbeats_missed = e->link.total_miss;
    lock(e);
    s->io_period_us = e->io.period_us;
    s->io_jitter_max_us = e->io.jitter_max_us;
    s->io_overruns = e->io.overruns;
    unlock(e);
    s->free_heap = (e->ports.free_heap != NULL) ? e->ports.free_heap(e->ports.ctx) : 0u;
    s->faults = e->stats.faults;
    s->heartbeat_period_ms = e->cfg.heartbeat_period_ms;
    s->miss_threshold = e->cfg.miss_threshold;
    s->io_report_period_ms = e->cfg.io_report_period_ms;
    if (e->ports.task_info != NULL) {
        s->n_tasks = e->ports.task_info(e->ports.ctx, s->tasks, ZL_TASKS_MAX);
        if (s->n_tasks > ZL_TASKS_MAX) {
            s->n_tasks = ZL_TASKS_MAX;
        }
    }
}

/* ---- lifecycle ----------------------------------------------------------- */

int zl_engine_init(zl_engine_t *e, const zl_engine_cfg_t *cfg, const zl_ports_t *ports)
{
    if (e == NULL || cfg == NULL || ports == NULL || ports->now_us == NULL || ports->send == NULL ||
        ports->recv == NULL) {
        return ZL_ERR_ARG;
    }
    memset(e, 0, sizeof(*e));
    e->ports = *ports;
    e->ecfg = *cfg;
    e->cfg = cfg->cfg;
    e->next_msg_id = 1u;
    e->codec = zl_codec_create();
    if (e->codec == NULL) {
        return ZL_ERR_ENCODE;
    }
    zl_codec_warmup(e->codec);
    zl_link_init(&e->link, e->cfg.heartbeat_period_ms, e->cfg.miss_threshold);
    zl_io_init(&e->io, &cfg->io, e->cfg.io_period_us);
    return ZL_OK;
}

void zl_engine_deinit(zl_engine_t *e)
{
    if (e != NULL && e->codec != NULL) {
        zl_codec_destroy(e->codec);
        e->codec = NULL;
    }
}

void zl_engine_link_up(zl_engine_t *e)
{
    uint64_t t = now_ms(e);
    (void)zl_link_start(&e->link, t);
    e->hello_acked = false;
    e->next_hb_ms = t + e->cfg.heartbeat_period_ms;
    e->last_io_report_ms = t;
    e->last_io_snapshot_ms = t;
    logf_(e, ZL_SEV_INFO, "link: endpoint bound, handshake started");
    send_hello(e);
    send_heartbeat(e);
}

void zl_engine_link_down(zl_engine_t *e, const char *reason)
{
    zl_msg_t m;
    prep(e, &m, ZL_MSG_GOODBYE);
    (void)snprintf(m.u.goodbye.reason, sizeof(m.u.goodbye.reason), "%s", reason != NULL ? reason : "shutdown");
    (void)send_msg(e, &m);
    (void)zl_link_stop(&e->link);
    logf_(e, ZL_SEV_INFO, "link: down (%s)", m.u.goodbye.reason);
}

zl_link_state_t zl_engine_link_state(const zl_engine_t *e)
{
    return e->link.state;
}

void zl_engine_note_fault(zl_engine_t *e)
{
    e->stats.faults++;
}

/* ---- I/O task ------------------------------------------------------------ */

void zl_engine_io_tick(zl_engine_t *e)
{
    uint64_t t = e->ports.now_us(e->ports.ctx);
    uint32_t raw = (e->ports.gpio_read != NULL) ? e->ports.gpio_read(e->ports.ctx) : 0u;
    uint32_t out_mask = 0u;
    uint32_t out_val = 0u;

    lock(e);
    (void)zl_io_sample(&e->io, t, raw);
    if (e->outputs_dirty) {
        out_mask = e->io.cfg.writable_mask;
        out_val = e->pending_outputs;
        e->outputs_dirty = false;
    }
    unlock(e);
    if (out_mask != 0u && e->ports.gpio_write != NULL) {
        e->ports.gpio_write(e->ports.ctx, out_mask, out_val);
    }
}

/* ---- message handling ---------------------------------------------------- */

static void on_state_change(zl_engine_t *e, bool changed)
{
    if (changed) {
        logf_(e, ZL_SEV_INFO, "link: %s", zl_link_state_name(e->link.state));
        if (e->link.state == ZL_LINK_HANDSHAKE) {
            e->hello_acked = false;
            send_hello(e);
        }
    }
}

static void handle(zl_engine_t *e, const zl_msg_t *m)
{
    uint64_t t = now_ms(e);
    bool changed;

    if (e->link.state == ZL_LINK_DOWN) {
        return; /* endpoint not bound; ignore stragglers */
    }
    if (m->type == ZL_MSG_GOODBYE) {
        /* Goodbye is a liveness event, but feeding it through on_rx() first
         * would transiently report Up when the link was in Handshake or
         * Degraded, before the goodbye returns it to Handshake. */
        logf_(e, ZL_SEV_INFO, "rx Goodbye: %s", m->u.goodbye.reason);
        on_state_change(e, zl_link_on_goodbye(&e->link, t));
        return;
    }
    changed = zl_link_on_rx(&e->link, t);
    on_state_change(e, changed);

    switch (m->type) {
    case ZL_MSG_HELLO: {
        zl_msg_t r;
        bool ok = (m->u.hello.proto_version == ZL_PROTO_VERSION);
        if (zl_link_note_boot(&e->link, m->u.hello.boot_id)) {
            logf_(e, ZL_SEV_WARN, "peer restarted (boot_id %lu)", (unsigned long)m->u.hello.boot_id);
        }
        logf_(e, ZL_SEV_INFO, "rx Hello role=%d proto=%u fw=%u.%u.%u build=%s", (int)m->u.hello.role,
              (unsigned)m->u.hello.proto_version, (unsigned)m->u.hello.fw_version.major,
              (unsigned)m->u.hello.fw_version.minor, (unsigned)m->u.hello.fw_version.patch, m->u.hello.build);
        prep(e, &r, ZL_MSG_HELLO_ACK);
        r.u.hello_ack.role = ZL_ROLE_RPU;
        r.u.hello_ack.proto_version = ZL_PROTO_VERSION;
        r.u.hello_ack.accepted = ok;
        r.u.hello_ack.boot_id = e->ecfg.boot_id;
        (void)send_msg(e, &r);
        e->stats.incompatible_peer = !ok;
        if (!ok) {
            logf_(e, ZL_SEV_ERROR, "peer protocol %u incompatible with %u", (unsigned)m->u.hello.proto_version,
                  (unsigned)ZL_PROTO_VERSION);
        }
        break;
    }
    case ZL_MSG_HELLO_ACK:
        e->hello_acked = true;
        (void)zl_link_note_boot(&e->link, m->u.hello_ack.boot_id);
        e->stats.incompatible_peer = !m->u.hello_ack.accepted;
        logf_(e, ZL_SEV_INFO, "rx HelloAck accepted=%d", m->u.hello_ack.accepted ? 1 : 0);
        break;
    case ZL_MSG_HEARTBEAT:
        e->stats.hb_rx++;
        zl_link_note_seq(&e->link, m->u.heartbeat.seq);
        logf_(e, ZL_SEV_INFO, "rx Heartbeat seq=%lu up=%llums", (unsigned long)m->u.heartbeat.seq,
              (unsigned long long)m->u.heartbeat.uptime_ms);
        break;
    case ZL_MSG_GET_STATUS: {
        zl_msg_t r;
        prep(e, &r, ZL_MSG_STATUS);
        r.msg_id = m->msg_id; /* a Status reply reuses the request's msg_id */
        zl_engine_fill_status(e, &r.u.status);
        (void)send_msg(e, &r);
        break;
    }
    case ZL_MSG_SET_OUTPUT: {
        uint32_t newv = 0u;
        zl_result_t res;
        lock(e);
        res = zl_io_set_output(&e->io, m->u.set_output.mask, m->u.set_output.value, &newv);
        if (res == ZL_RES_OK) {
            e->pending_outputs = newv;
            e->outputs_dirty = true;
        }
        unlock(e);
        send_ack(e, m->msg_id, res, res == ZL_RES_OK ? NULL : "pin not writable");
        break;
    }
    case ZL_MSG_SET_CONFIG: {
        zl_cfg_t nc = e->cfg;
        zl_result_t res = zl_cfg_apply(&nc, &m->u.set_config);
        if (res == ZL_RES_OK) {
            e->cfg = nc;
            zl_link_reconfigure(&e->link, t, nc.heartbeat_period_ms, nc.miss_threshold);
            lock(e);
            zl_io_set_period(&e->io, nc.io_period_us);
            unlock(e);
            e->next_hb_ms = t + nc.heartbeat_period_ms;
            logf_(e, ZL_SEV_INFO, "config: hb=%ums miss=%u io=%luus rpt=%ums", (unsigned)nc.heartbeat_period_ms,
                  (unsigned)nc.miss_threshold, (unsigned long)nc.io_period_us, (unsigned)nc.io_report_period_ms);
        }
        send_ack(e, m->msg_id, res, res == ZL_RES_OK ? NULL : "value out of range");
        break;
    }
    case ZL_MSG_ACK:
    case ZL_MSG_LOG:
    case ZL_MSG_IO_SAMPLE:
    case ZL_MSG_STATUS:
        break; /* RPU does not act on these */
    default:
        e->stats.rx_unknown++;
        break;
    }
}

/* ---- poll ---------------------------------------------------------------- */

void zl_engine_poll(zl_engine_t *e)
{
    uint64_t t;
    int guard = 16; /* bound the work done per call */

    while (guard-- > 0) {
        zl_msg_t m;
        int rc;
        const int n = e->ports.recv(e->ports.ctx, e->rxbuf, sizeof(e->rxbuf));
        if (n <= 0) {
            break;
        }
        rc = zl_decode(e->rxbuf, (size_t)n, &m);
        if (rc == ZL_OK) {
            e->stats.msgs_rx++;
            handle(e, &m);
        } else if (rc == ZL_ERR_NO_PAYLOAD) {
            e->stats.rx_unknown++;
        } else {
            e->stats.rx_invalid++;
            logf_(e, ZL_SEV_WARN, "rx invalid message (%s, %d bytes)", zl_err_name(rc), n);
        }
    }

    t = now_ms(e);
    if (e->link.state == ZL_LINK_DOWN) {
        return;
    }
    on_state_change(e, zl_link_tick(&e->link, t));

    if (t >= e->next_hb_ms) {
        if (!e->hello_acked) {
            send_hello(e); /* our Hello may have been sent before the peer was listening */
        }
        send_heartbeat(e);
        e->next_hb_ms += e->cfg.heartbeat_period_ms;
        if (e->next_hb_ms <= t) {
            e->next_hb_ms = t + e->cfg.heartbeat_period_ms;
        }
    }

    if (e->link.state == ZL_LINK_UP || e->link.state == ZL_LINK_DEGRADED) {
        bool edges;
        lock(e);
        edges = zl_io_has_edges(&e->io);
        unlock(e);
        if ((edges && (t - e->last_io_report_ms) >= e->cfg.io_report_period_ms) ||
            (t - e->last_io_snapshot_ms) >= ZL_IO_SNAPSHOT_MS) {
            send_io_sample(e, e->ports.now_us(e->ports.ctx));
            e->last_io_report_ms = t;
            e->last_io_snapshot_ms = t;
        }
    }
}

uint32_t zl_engine_next_wake_ms(zl_engine_t *e)
{
    uint64_t t = now_ms(e);
    uint64_t wake = e->next_hb_ms;
    if (e->link.state != ZL_LINK_DOWN && e->link.deadline_ms < wake) {
        wake = e->link.deadline_ms;
    }
    if (e->link.state == ZL_LINK_DOWN || wake <= t) {
        return (e->link.state == ZL_LINK_DOWN) ? 1000u : 0u;
    }
    return (uint32_t)(wake - t);
}
