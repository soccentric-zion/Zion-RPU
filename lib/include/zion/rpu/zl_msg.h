/**
 * @file zl_msg.h
 * @brief Plain-C message model for the zion-link protocol (decoded form).
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 *
 * The wire format is FlatBuffers (schema/zion_link.fbs). This header is the
 * in-memory form used by the rest of the firmware: decoding verifies the buffer
 * first, then copies every field into a zl_msg, so no code outside zl_codec.c
 * touches FlatBuffers memory.
 */
#ifndef ZION_RPU_ZL_MSG_H
#define ZION_RPU_ZL_MSG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Wire protocol version. Bump on breaking schema changes only. */
#define ZL_PROTO_VERSION 1u

/** Maximum RPMsg payload with the default 512-byte vring buffers (512 - 16 byte header). */
#define ZL_MAX_WIRE_BYTES 496u

#define ZL_STR_MAX 48u  /**< Max bytes (incl. NUL) kept for string fields. */
#define ZL_TASKS_MAX 6u /**< Max TaskInfo entries carried in Status. */
#define ZL_TASKNAME_MAX 12u

typedef enum { ZL_ROLE_UNKNOWN = 0, ZL_ROLE_APU = 1, ZL_ROLE_RPU = 2 } zl_role_t;

typedef enum {
    ZL_LINK_DOWN = 0,
    ZL_LINK_HANDSHAKE = 1,
    ZL_LINK_UP = 2,
    ZL_LINK_DEGRADED = 3,
    ZL_LINK_LOST = 4
} zl_link_state_t;

typedef enum { ZL_SEV_DEBUG = 0, ZL_SEV_INFO = 1, ZL_SEV_WARN = 2, ZL_SEV_ERROR = 3, ZL_SEV_FATAL = 4 } zl_severity_t;

typedef enum {
    ZL_RES_OK = 0,
    ZL_RES_UNSUPPORTED = 1,
    ZL_RES_BAD_ARGUMENT = 2,
    ZL_RES_BUSY = 3,
    ZL_RES_NOT_PERMITTED = 4,
    ZL_RES_INTERNAL = 5
} zl_result_t;

/** Capability bits advertised in Hello. */
enum {
    ZL_CAP_IO_SAMPLING = 1u << 0,
    ZL_CAP_SET_OUTPUT = 1u << 1,
    ZL_CAP_CONFIG = 1u << 2,
    ZL_CAP_STATUS = 1u << 3,
    ZL_CAP_LOG_FORWARD = 1u << 4
};

/** Message discriminator; values are independent of the schema's union tags. */
typedef enum {
    ZL_MSG_NONE = 0,
    ZL_MSG_HELLO,
    ZL_MSG_HELLO_ACK,
    ZL_MSG_GOODBYE,
    ZL_MSG_HEARTBEAT,
    ZL_MSG_IO_SAMPLE,
    ZL_MSG_SET_OUTPUT,
    ZL_MSG_SET_CONFIG,
    ZL_MSG_GET_STATUS,
    ZL_MSG_STATUS,
    ZL_MSG_ACK,
    ZL_MSG_LOG
} zl_msg_type_t;

typedef struct {
    uint8_t major, minor, patch;
} zl_version_t;

typedef struct {
    zl_role_t role;
    uint16_t proto_version;
    zl_version_t fw_version;
    char build[ZL_STR_MAX];
    uint32_t capabilities;
    uint32_t boot_id;
} zl_hello_t;

typedef struct {
    zl_role_t role;
    uint16_t proto_version;
    bool accepted;
    uint32_t boot_id;
} zl_hello_ack_t;

typedef struct {
    char reason[ZL_STR_MAX];
} zl_goodbye_t;

typedef struct {
    uint32_t seq;
    uint64_t uptime_ms;
    zl_link_state_t peer_state;
    uint32_t peer_last_seq;
    uint8_t load_pct;
} zl_heartbeat_t;

typedef struct {
    uint64_t ts_us;
    uint32_t inputs;
    uint32_t outputs;
    uint32_t edges;
    uint32_t sample_seq;
} zl_io_sample_t;

typedef struct {
    uint32_t mask;
    uint32_t value;
} zl_set_output_t;

typedef struct {
    uint16_t heartbeat_period_ms;
    uint8_t miss_threshold;
    uint32_t io_period_us;
    uint16_t io_report_period_ms;
} zl_set_config_t;

typedef struct {
    char name[ZL_TASKNAME_MAX];
    uint32_t stack_hwm_words;
    uint8_t runtime_pct;
} zl_task_info_t;

typedef struct {
    zl_role_t role;
    uint64_t uptime_ms;
    zl_link_state_t state;
    uint32_t heartbeats_tx;
    uint32_t heartbeats_rx;
    uint32_t heartbeats_missed;
    uint32_t io_period_us;
    uint32_t io_jitter_max_us;
    uint32_t io_overruns;
    uint32_t free_heap;
    uint32_t faults;
    zl_task_info_t tasks[ZL_TASKS_MAX];
    uint8_t n_tasks;
    uint16_t heartbeat_period_ms;
    uint8_t miss_threshold;
    uint16_t io_report_period_ms;
} zl_status_t;

typedef struct {
    uint32_t ref_id;
    zl_result_t result;
    char detail[ZL_STR_MAX];
} zl_ack_t;

typedef struct {
    zl_severity_t severity;
    char text[ZL_STR_MAX];
} zl_log_t;

/** A complete decoded (or to-be-encoded) message. */
typedef struct {
    zl_msg_type_t type;
    uint32_t msg_id;
    uint64_t ts_ms;
    union {
        zl_hello_t hello;
        zl_hello_ack_t hello_ack;
        zl_goodbye_t goodbye;
        zl_heartbeat_t heartbeat;
        zl_io_sample_t io_sample;
        zl_set_output_t set_output;
        zl_set_config_t set_config;
        zl_status_t status;
        zl_ack_t ack;
        zl_log_t log;
    } u;
} zl_msg_t;

/** Human-readable name of a message type, never NULL. */
const char *zl_msg_type_name(zl_msg_type_t t);
/** Human-readable name of a link state, never NULL. */
const char *zl_link_state_name(zl_link_state_t s);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_ZL_MSG_H */
