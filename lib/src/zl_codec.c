/**
 * @file zl_codec.c
 * @brief FlatBuffers encode/decode for zion-link (flatcc backed).
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#include "zion/rpu/zl_codec.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "flatcc/flatcc_builder.h"
#include "zion_link_builder.h"
#include "zion_link_reader.h"
#include "zion_link_verifier.h"

#undef ns
#define ns(x) FLATBUFFERS_WRAP_NAMESPACE(zion_link, x)

struct zl_codec {
    flatcc_builder_t b;
};

/* ---- helpers ------------------------------------------------------------- */

static void copy_str(char *dst, size_t cap, flatbuffers_string_t s)
{
    size_t n = 0;
    if (s != NULL) {
        n = flatbuffers_string_len(s);
        if (n >= cap) {
            n = cap - 1u;
        }
        memcpy(dst, s, n);
    }
    dst[n] = '\0';
}

static flatbuffers_string_ref_t mk_str(flatcc_builder_t *B, const char *s, size_t cap)
{
    size_t n = 0;
    while (n < cap && s[n] != '\0') {
        n++;
    }
    return flatbuffers_string_create(B, s, n);
}

/* ---- lifecycle ----------------------------------------------------------- */

zl_codec_t *zl_codec_create(void)
{
    zl_codec_t *c = (zl_codec_t *)calloc(1, sizeof(*c));
    if (c == NULL) {
        return NULL;
    }
    if (flatcc_builder_init(&c->b) != 0) {
        free(c);
        return NULL;
    }
    return c;
}

void zl_codec_destroy(zl_codec_t *c)
{
    if (c != NULL) {
        flatcc_builder_clear(&c->b);
        free(c);
    }
}

void zl_codec_warmup(zl_codec_t *c)
{
    zl_msg_t m;
    uint8_t buf[ZL_MAX_WIRE_BYTES];
    size_t i;

    memset(&m, 0, sizeof(m));
    m.type = ZL_MSG_STATUS;
    m.u.status.n_tasks = ZL_TASKS_MAX;
    for (i = 0; i < ZL_TASKS_MAX; i++) {
        memset(m.u.status.tasks[i].name, 'x', ZL_TASKNAME_MAX - 1u);
    }
    (void)zl_encode(c, &m, buf, sizeof(buf));
    memset(&m, 0, sizeof(m));
    m.type = ZL_MSG_HELLO;
    memset(m.u.hello.build, 'x', ZL_STR_MAX - 1u);
    (void)zl_encode(c, &m, buf, sizeof(buf));
}

/* ---- encode -------------------------------------------------------------- */

/* cppcheck-suppress-begin internalAstError ; flatcc's namespace macros confuse cppcheck's parser */
static ns(Payload_union_ref_t) build_payload(flatcc_builder_t *B, const zl_msg_t *m)
{
    const zl_msg_t *p = m;
    switch (m->type) {
    case ZL_MSG_HELLO: {
        ns(Version_t) v;
        flatbuffers_string_ref_t build = mk_str(B, p->u.hello.build, ZL_STR_MAX);
        ns(Version_assign)(&v, p->u.hello.fw_version.major, p->u.hello.fw_version.minor, p->u.hello.fw_version.patch,
                           0);
        return ns(Payload_as_Hello)(ns(Hello_create)(B, (ns(Role_enum_t))p->u.hello.role, p->u.hello.proto_version, &v,
                                                     build, p->u.hello.capabilities, p->u.hello.boot_id));
    }
    case ZL_MSG_HELLO_ACK:
        return ns(Payload_as_HelloAck)(ns(HelloAck_create)(B, (ns(Role_enum_t))p->u.hello_ack.role,
                                                           p->u.hello_ack.proto_version,
                                                           p->u.hello_ack.accepted ? 1 : 0, p->u.hello_ack.boot_id));
    case ZL_MSG_GOODBYE:
        return ns(Payload_as_Goodbye)(ns(Goodbye_create)(B, mk_str(B, p->u.goodbye.reason, ZL_STR_MAX)));
    case ZL_MSG_HEARTBEAT:
        return ns(Payload_as_Heartbeat)(ns(Heartbeat_create)(B, p->u.heartbeat.seq, p->u.heartbeat.uptime_ms,
                                                             (ns(LinkState_enum_t))p->u.heartbeat.peer_state,
                                                             p->u.heartbeat.peer_last_seq, p->u.heartbeat.load_pct));
    case ZL_MSG_IO_SAMPLE:
        return ns(Payload_as_IoSample)(ns(IoSample_create)(B, p->u.io_sample.ts_us, p->u.io_sample.inputs,
                                                           p->u.io_sample.outputs, p->u.io_sample.edges,
                                                           p->u.io_sample.sample_seq));
    case ZL_MSG_SET_OUTPUT:
        return ns(Payload_as_SetOutput)(ns(SetOutput_create)(B, p->u.set_output.mask, p->u.set_output.value));
    case ZL_MSG_SET_CONFIG:
        return ns(Payload_as_SetConfig)(
            ns(SetConfig_create)(B, p->u.set_config.heartbeat_period_ms, p->u.set_config.miss_threshold,
                                 p->u.set_config.io_period_us, p->u.set_config.io_report_period_ms));
    case ZL_MSG_GET_STATUS:
        return ns(Payload_as_GetStatus)(ns(GetStatus_create)(B));
    case ZL_MSG_STATUS: {
        const zl_status_t *s = &p->u.status;
        ns(TaskInfo_vec_ref_t) tv = 0;
        uint8_t i;
        if (s->n_tasks > ZL_TASKS_MAX) {
            return ns(Payload_as_NONE)();
        }
        {
            /* task name strings first: strings cannot be created inside an open vector.
             * An empty vector is built when there are no tasks: flatcc rejects a null ref. */
            flatbuffers_string_ref_t names[ZL_TASKS_MAX];
            for (i = 0; i < s->n_tasks; i++) {
                names[i] = mk_str(B, s->tasks[i].name, ZL_TASKNAME_MAX);
            }
            if (ns(TaskInfo_vec_start)(B) != 0) {
                return ns(Payload_as_NONE)();
            }
            for (i = 0; i < s->n_tasks; i++) {
                if (ns(TaskInfo_vec_push_create)(B, names[i], s->tasks[i].stack_hwm_words, s->tasks[i].runtime_pct) ==
                    NULL) {
                    return ns(Payload_as_NONE)();
                }
            }
            tv = ns(TaskInfo_vec_end)(B);
        }
        return ns(Payload_as_Status)(ns(Status_create)(
            B, (ns(Role_enum_t))s->role, s->uptime_ms, (ns(LinkState_enum_t))s->state, s->heartbeats_tx,
            s->heartbeats_rx, s->heartbeats_missed, s->io_period_us, s->io_jitter_max_us, s->io_overruns, s->free_heap,
            s->faults, tv, s->heartbeat_period_ms, s->miss_threshold, s->io_report_period_ms));
    }
    case ZL_MSG_ACK:
        return ns(Payload_as_Ack)(ns(Ack_create)(B, p->u.ack.ref_id, (ns(Result_enum_t))p->u.ack.result,
                                                 mk_str(B, p->u.ack.detail, ZL_STR_MAX)));
    case ZL_MSG_LOG:
        return ns(Payload_as_Log)(
            ns(Log_create)(B, (ns(Severity_enum_t))p->u.log.severity, mk_str(B, p->u.log.text, ZL_STR_MAX)));
    case ZL_MSG_NONE:
    default:
        return ns(Payload_as_NONE)();
    }
}

/* cppcheck-suppress-end internalAstError */
int zl_encode(zl_codec_t *c, const zl_msg_t *m, uint8_t *buf, size_t cap)
{
    ns(Payload_union_ref_t) pl;
    size_t sz;

    if (c == NULL || m == NULL || buf == NULL || cap == 0u) {
        return ZL_ERR_ARG;
    }
    if (m->type == ZL_MSG_NONE) {
        return ZL_ERR_NO_PAYLOAD;
    }
    if (m->type == ZL_MSG_STATUS && m->u.status.n_tasks > ZL_TASKS_MAX) {
        return ZL_ERR_RANGE;
    }
    flatcc_builder_reset(&c->b);
    pl = build_payload(&c->b, m);
    if (pl.type == ns(Payload_NONE) || pl.value == 0) {
        return ZL_ERR_ENCODE;
    }
    if (ns(Envelope_create_as_root)(&c->b, m->msg_id, m->ts_ms, pl) == 0) {
        return ZL_ERR_ENCODE;
    }
    sz = flatcc_builder_get_buffer_size(&c->b);
    if (sz == 0u || sz > cap || sz > ZL_MAX_WIRE_BYTES) {
        return ZL_ERR_TOO_BIG;
    }
    if (flatcc_builder_copy_buffer(&c->b, buf, sz) == NULL) {
        return ZL_ERR_ENCODE;
    }
    return (int)sz;
}

/* ---- decode -------------------------------------------------------------- */

int zl_decode(const uint8_t *buf, size_t len, zl_msg_t *out)
{
    /* The FlatBuffers verifier rejects buffers that are not 8-byte aligned. RPMsg payloads and
     * struct members are not guaranteed to be, so misaligned input is copied to an aligned buffer. */
    _Alignas(16) uint8_t aligned[ZL_MAX_WIRE_BYTES];
    ns(Envelope_table_t) e;
    flatbuffers_generic_t g;

    if (out == NULL) {
        return ZL_ERR_ARG;
    }
    memset(out, 0, sizeof(*out));
    if (buf == NULL || len == 0u) {
        return ZL_ERR_ARG;
    }
    if (len > ZL_MAX_WIRE_BYTES) {
        return ZL_ERR_TOO_BIG;
    }
    if (((uintptr_t)buf & 15u) != 0u) {
        memcpy(aligned, buf, len);
        buf = aligned;
    }
    if (ns(Envelope_verify_as_root_with_identifier)(buf, len, ns(Envelope_file_identifier)) != flatcc_verify_ok) {
        return ZL_ERR_VERIFY;
    }
    e = ns(Envelope_as_root)(buf);
    out->msg_id = ns(Envelope_msg_id)(e);
    out->ts_ms = ns(Envelope_ts_ms)(e);
    g = ns(Envelope_payload)(e);
    if (ns(Envelope_payload_type)(e) != ns(Payload_NONE) && g == NULL) {
        /* the verifier accepts a union type tag whose value offset is absent: reject it here */
        return ZL_ERR_VERIFY;
    }

    switch (ns(Envelope_payload_type)(e)) {
    case ns(Payload_Hello): {
        ns(Hello_table_t) t = (ns(Hello_table_t))g;
        ns(Version_struct_t) v = ns(Hello_fw_version)(t);
        out->type = ZL_MSG_HELLO;
        out->u.hello.role = (zl_role_t)ns(Hello_role)(t);
        out->u.hello.proto_version = ns(Hello_proto_version)(t);
        if (v != NULL) {
            out->u.hello.fw_version.major = v->major;
            out->u.hello.fw_version.minor = v->minor;
            out->u.hello.fw_version.patch = v->patch;
        }
        copy_str(out->u.hello.build, sizeof(out->u.hello.build), ns(Hello_build)(t));
        out->u.hello.capabilities = ns(Hello_capabilities)(t);
        out->u.hello.boot_id = ns(Hello_boot_id)(t);
        break;
    }
    case ns(Payload_HelloAck): {
        ns(HelloAck_table_t) t = (ns(HelloAck_table_t))g;
        out->type = ZL_MSG_HELLO_ACK;
        out->u.hello_ack.role = (zl_role_t)ns(HelloAck_role)(t);
        out->u.hello_ack.proto_version = ns(HelloAck_proto_version)(t);
        out->u.hello_ack.accepted = ns(HelloAck_accepted)(t) != 0;
        out->u.hello_ack.boot_id = ns(HelloAck_boot_id)(t);
        break;
    }
    case ns(Payload_Goodbye): {
        ns(Goodbye_table_t) t = (ns(Goodbye_table_t))g;
        out->type = ZL_MSG_GOODBYE;
        copy_str(out->u.goodbye.reason, sizeof(out->u.goodbye.reason), ns(Goodbye_reason)(t));
        break;
    }
    case ns(Payload_Heartbeat): {
        ns(Heartbeat_table_t) t = (ns(Heartbeat_table_t))g;
        out->type = ZL_MSG_HEARTBEAT;
        out->u.heartbeat.seq = ns(Heartbeat_seq)(t);
        out->u.heartbeat.uptime_ms = ns(Heartbeat_uptime_ms)(t);
        out->u.heartbeat.peer_state = (zl_link_state_t)ns(Heartbeat_peer_state)(t);
        out->u.heartbeat.peer_last_seq = ns(Heartbeat_peer_last_seq)(t);
        out->u.heartbeat.load_pct = ns(Heartbeat_load_pct)(t);
        break;
    }
    case ns(Payload_IoSample): {
        ns(IoSample_table_t) t = (ns(IoSample_table_t))g;
        out->type = ZL_MSG_IO_SAMPLE;
        out->u.io_sample.ts_us = ns(IoSample_ts_us)(t);
        out->u.io_sample.inputs = ns(IoSample_inputs)(t);
        out->u.io_sample.outputs = ns(IoSample_outputs)(t);
        out->u.io_sample.edges = ns(IoSample_edges)(t);
        out->u.io_sample.sample_seq = ns(IoSample_sample_seq)(t);
        break;
    }
    case ns(Payload_SetOutput): {
        ns(SetOutput_table_t) t = (ns(SetOutput_table_t))g;
        out->type = ZL_MSG_SET_OUTPUT;
        out->u.set_output.mask = ns(SetOutput_mask)(t);
        out->u.set_output.value = ns(SetOutput_value)(t);
        break;
    }
    case ns(Payload_SetConfig): {
        ns(SetConfig_table_t) t = (ns(SetConfig_table_t))g;
        out->type = ZL_MSG_SET_CONFIG;
        out->u.set_config.heartbeat_period_ms = ns(SetConfig_heartbeat_period_ms)(t);
        out->u.set_config.miss_threshold = ns(SetConfig_miss_threshold)(t);
        out->u.set_config.io_period_us = ns(SetConfig_io_period_us)(t);
        out->u.set_config.io_report_period_ms = ns(SetConfig_io_report_period_ms)(t);
        break;
    }
    case ns(Payload_GetStatus):
        out->type = ZL_MSG_GET_STATUS;
        break;
    case ns(Payload_Status): {
        ns(Status_table_t) t = (ns(Status_table_t))g;
        ns(TaskInfo_vec_t) tv = ns(Status_tasks)(t);
        size_t n, i;
        zl_status_t *s = &out->u.status;
        out->type = ZL_MSG_STATUS;
        s->role = (zl_role_t)ns(Status_role)(t);
        s->uptime_ms = ns(Status_uptime_ms)(t);
        s->state = (zl_link_state_t)ns(Status_state)(t);
        s->heartbeats_tx = ns(Status_heartbeats_tx)(t);
        s->heartbeats_rx = ns(Status_heartbeats_rx)(t);
        s->heartbeats_missed = ns(Status_heartbeats_missed)(t);
        s->io_period_us = ns(Status_io_period_us)(t);
        s->io_jitter_max_us = ns(Status_io_jitter_max_us)(t);
        s->io_overruns = ns(Status_io_overruns)(t);
        s->free_heap = ns(Status_free_heap)(t);
        s->faults = ns(Status_faults)(t);
        s->heartbeat_period_ms = ns(Status_heartbeat_period_ms)(t);
        s->miss_threshold = ns(Status_miss_threshold)(t);
        s->io_report_period_ms = ns(Status_io_report_period_ms)(t);
        n = (tv != NULL) ? ns(TaskInfo_vec_len)(tv) : 0u;
        if (n > ZL_TASKS_MAX) {
            n = ZL_TASKS_MAX;
        }
        for (i = 0; i < n; i++) {
            ns(TaskInfo_table_t) ti = ns(TaskInfo_vec_at)(tv, i);
            copy_str(s->tasks[i].name, sizeof(s->tasks[i].name), ns(TaskInfo_name)(ti));
            s->tasks[i].stack_hwm_words = ns(TaskInfo_stack_hwm_words)(ti);
            s->tasks[i].runtime_pct = ns(TaskInfo_runtime_pct)(ti);
        }
        s->n_tasks = (uint8_t)n;
        break;
    }
    case ns(Payload_Ack): {
        ns(Ack_table_t) t = (ns(Ack_table_t))g;
        out->type = ZL_MSG_ACK;
        out->u.ack.ref_id = ns(Ack_ref_id)(t);
        out->u.ack.result = (zl_result_t)ns(Ack_result)(t);
        copy_str(out->u.ack.detail, sizeof(out->u.ack.detail), ns(Ack_detail)(t));
        break;
    }
    case ns(Payload_Log): {
        ns(Log_table_t) t = (ns(Log_table_t))g;
        out->type = ZL_MSG_LOG;
        out->u.log.severity = (zl_severity_t)ns(Log_severity)(t);
        copy_str(out->u.log.text, sizeof(out->u.log.text), ns(Log_text)(t));
        break;
    }
    default:
        /* NONE or a union member newer than this build: ignore per protocol rules */
        memset(out, 0, sizeof(*out));
        return ZL_ERR_NO_PAYLOAD;
    }
    return ZL_OK;
}

const char *zl_err_name(int err)
{
    switch (err) {
    case ZL_OK:
        return "ok";
    case ZL_ERR_ARG:
        return "bad-argument";
    case ZL_ERR_TOO_BIG:
        return "too-big";
    case ZL_ERR_VERIFY:
        return "verify-failed";
    case ZL_ERR_NO_PAYLOAD:
        return "no-payload";
    case ZL_ERR_ENCODE:
        return "encode-failed";
    case ZL_ERR_RANGE:
        return "out-of-range";
    default:
        return "unknown";
    }
}

const char *zl_msg_type_name(zl_msg_type_t t)
{
    switch (t) {
    case ZL_MSG_HELLO:
        return "Hello";
    case ZL_MSG_HELLO_ACK:
        return "HelloAck";
    case ZL_MSG_GOODBYE:
        return "Goodbye";
    case ZL_MSG_HEARTBEAT:
        return "Heartbeat";
    case ZL_MSG_IO_SAMPLE:
        return "IoSample";
    case ZL_MSG_SET_OUTPUT:
        return "SetOutput";
    case ZL_MSG_SET_CONFIG:
        return "SetConfig";
    case ZL_MSG_GET_STATUS:
        return "GetStatus";
    case ZL_MSG_STATUS:
        return "Status";
    case ZL_MSG_ACK:
        return "Ack";
    case ZL_MSG_LOG:
        return "Log";
    default:
        return "None";
    }
}

const char *zl_link_state_name(zl_link_state_t s)
{
    switch (s) {
    case ZL_LINK_DOWN:
        return "down";
    case ZL_LINK_HANDSHAKE:
        return "handshake";
    case ZL_LINK_UP:
        return "up";
    case ZL_LINK_DEGRADED:
        return "degraded";
    case ZL_LINK_LOST:
        return "lost";
    default:
        return "unknown";
    }
}
