/**
 * @file zp_server.h
 * @brief Portable APU <-> RPU IPC benchmark server (control channel + method plugins).
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#ifndef ZION_RPU_ZP_SERVER_H
#define ZION_RPU_ZP_SERVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zion/rpu/zp_proto.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool available;
    uint32_t max_payload;
    uint32_t flags;
    char reason[ZP_REASON_MAX];
} zp_method_caps_t;

typedef struct zp_server zp_server_t;

typedef struct {
    void *ctx;
    uint64_t (*now_us)(void *ctx);
    int (*send)(void *ctx, const uint8_t *buf, size_t len); /* control link */
    int (*recv)(void *ctx, uint8_t *buf, size_t cap);       /* 0 = none, <0 = error */
    void (*log)(void *ctx, int level, const char *msg);
    /** Map the shared region for @p method. Return 0 on success, negative if unavailable. */
    int (*map_shm)(void *ctx, uint32_t method, size_t size, void **out);
    void (*unmap_shm)(void *ctx, uint32_t method, void *ptr, size_t size);
    /** Platform availability/capabilities for @p method. Optional. */
    void (*caps)(void *ctx, uint32_t method, zp_method_caps_t *out);
    /** Optional IPI message transport (ZynqMP IPI on R5, socket in host sim). */
    int (*ipi_send)(void *ctx, const uint8_t *buf, size_t len);
    int (*ipi_recv)(void *ctx, uint8_t *buf, size_t cap);
} zp_ports_t;

typedef struct {
    uint32_t id;
    const char *name;
    void (*caps)(zp_server_t *s, zp_method_caps_t *out);
    int (*open)(zp_server_t *s, uint32_t method);
    void (*close)(zp_server_t *s);
    int (*send)(zp_server_t *s, const uint8_t *frame, uint32_t len);
    int (*recv)(zp_server_t *s, uint8_t *buf, uint32_t cap, uint32_t *out_len);
} zp_method_ops_t;

struct zp_server {
    zp_ports_t ports;
    zp_shm_t *shm;
    uint32_t shm_method;
    void *shm_ptr;
    size_t shm_size;
    bool active;
    uint32_t session;
    uint32_t method_id;
    const zp_method_ops_t *method;
    uint32_t test;
    uint32_t size;
    uint32_t count;
    uint32_t rate_pps;
    uint32_t direction;
    uint32_t timeout_ms;
    uint32_t start_flags;

    uint32_t tx_seq;
    uint32_t tx_sent;
    uint32_t tx_acked;
    uint32_t rx_count;
    uint32_t lost;
    uint32_t corrupted;
    uint32_t timeouts;
    uint64_t bytes;
    uint64_t start_us;
    uint64_t phase_start_us;
    uint64_t tx_ts[1024];
    uint8_t ack_flags[1024];
    uint32_t lat[4096];
    uint32_t lat_count;
    uint64_t lat_sum;
    uint64_t lat_min;
    uint64_t lat_max;

    uint8_t txbuf[ZP_HDR_SIZE + ZP_MAX_PAYLOAD];
    uint8_t rxbuf[ZP_HDR_SIZE + ZP_MAX_PAYLOAD];
};

void zp_server_init(zp_server_t *s, const zp_ports_t *ports);
/** Non-blocking: drain control messages, poll the active data method, drive timers. */
void zp_server_poll(zp_server_t *s);
void zp_server_handle_control(zp_server_t *s, const uint8_t *buf, size_t len);
/** Platform caps helper: calls ports.caps if provided, otherwise method default. */
void zp_server_method_caps(zp_server_t *s, uint32_t method, zp_method_caps_t *out);

/* Method registry / helpers (implemented by per-method plugin modules). */
const zp_method_ops_t *zp_method_find(uint32_t id);
const zp_method_ops_t *zp_method_at(uint32_t index);
uint32_t zp_method_count(void);

/* Shared-memory plugin helper (used by OCM/TCM/DDR/IPI ring/libmetal modules). */
void zp_shm_method_caps(zp_server_t *s, uint32_t method, zp_method_caps_t *out);
int zp_shm_method_open(zp_server_t *s, uint32_t method);
void zp_shm_method_close(zp_server_t *s);
int zp_shm_method_send(zp_server_t *s, const uint8_t *frame, uint32_t len);
int zp_shm_method_recv(zp_server_t *s, uint8_t *buf, uint32_t cap, uint32_t *out_len);
/* Simple unavailable plugin helper. */
void zp_unavailable_caps(const char *reason, zp_method_caps_t *out);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_ZP_SERVER_H */
