/**
 * @file zl_engine.h
 * @brief zion-link protocol engine: handshake, heartbeat both ways, I/O reporting, control.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 *
 * The engine is OS-independent. A platform supplies zl_ports_t (clock, RPMsg send/recv,
 * GPIO, log) and drives two entry points:
 *   - zl_engine_io_tick()  at a fixed rate (the real-time I/O task)
 *   - zl_engine_poll()     whenever a message arrived or zl_engine_next_wake_ms() elapsed
 * Both may run on different tasks; the optional lock/unlock ports guard shared state.
 */
#ifndef ZION_RPU_ZL_ENGINE_H
#define ZION_RPU_ZL_ENGINE_H

#include "zion/rpu/zl_cfg.h"
#include "zion/rpu/zl_codec.h"
#include "zion/rpu/zl_io.h"
#include "zion/rpu/zl_link.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void *ctx;
    uint64_t (*now_us)(void *ctx);                                     /**< monotonic microseconds */
    int (*send)(void *ctx, const uint8_t *buf, size_t len);            /**< 0 = ok, <0 = failed/no buffer */
    int (*recv)(void *ctx, uint8_t *buf, size_t cap);                  /**< >0 length, 0 nothing pending, <0 error */
    uint32_t (*gpio_read)(void *ctx);                                  /**< raw input levels */
    void (*gpio_write)(void *ctx, uint32_t mask, uint32_t value);      /**< drive outputs */
    void (*log)(void *ctx, zl_severity_t sev, const char *msg);        /**< local console log (may be NULL) */
    uint32_t (*free_heap)(void *ctx);                                  /**< may be NULL */
    uint8_t (*load_pct)(void *ctx);                                    /**< may be NULL */
    uint8_t (*task_info)(void *ctx, zl_task_info_t *out, uint8_t max); /**< may be NULL */
    void (*lock)(void *ctx);                                           /**< may be NULL */
    void (*unlock)(void *ctx);                                         /**< may be NULL */
} zl_ports_t;

typedef struct {
    zl_version_t fw_version;
    const char *build; /**< short build id, e.g. git hash */
    uint32_t boot_id;  /**< must differ on every boot (e.g. from a free-running timer) */
    uint32_t capabilities;
    zl_io_cfg_t io;
    zl_cfg_t cfg;
} zl_engine_cfg_t;

typedef struct {
    uint32_t hb_tx, hb_rx;
    uint32_t msgs_tx, msgs_rx;
    uint32_t tx_errors;
    uint32_t rx_invalid; /**< buffers rejected by the verifier */
    uint32_t rx_unknown; /**< valid envelope, unknown/unsupported payload */
    uint32_t faults;     /**< bumped by the platform on abort/stack/etc. */
    bool incompatible_peer;
} zl_engine_stats_t;

typedef struct {
    zl_ports_t ports;
    zl_engine_cfg_t ecfg;
    zl_cfg_t cfg;
    zl_codec_t *codec;
    zl_link_t link;
    zl_io_t io;
    zl_engine_stats_t stats;
    uint32_t next_msg_id;
    uint32_t hb_seq;
    uint64_t next_hb_ms;
    uint64_t last_io_report_ms;
    uint64_t last_io_snapshot_ms;
    uint32_t pending_outputs;
    bool outputs_dirty;
    bool hello_acked; /**< peer acknowledged our Hello; until then it is re-sent every heartbeat period */
    _Alignas(16) uint8_t txbuf[ZL_MAX_WIRE_BYTES];
    _Alignas(16) uint8_t rxbuf[ZL_MAX_WIRE_BYTES];
} zl_engine_t;

/** @return ZL_OK or a negative zl_err_t (allocation failure). */
int zl_engine_init(zl_engine_t *e, const zl_engine_cfg_t *cfg, const zl_ports_t *ports);
void zl_engine_deinit(zl_engine_t *e);

/** RPMsg endpoint is bound: start the link and send Hello. */
void zl_engine_link_up(zl_engine_t *e);
/** Endpoint torn down: send Goodbye (best effort) and stop the link. */
void zl_engine_link_down(zl_engine_t *e, const char *reason);

/** Fixed-rate I/O step: read pins, debounce, drive pending outputs. */
void zl_engine_io_tick(zl_engine_t *e);
/** Drain received messages, run timers, emit heartbeats and I/O reports. */
void zl_engine_poll(zl_engine_t *e);
/** Milliseconds until poll() has timer work to do (0 = now). Useful for task sleeps. */
uint32_t zl_engine_next_wake_ms(zl_engine_t *e);

zl_link_state_t zl_engine_link_state(const zl_engine_t *e);
void zl_engine_fill_status(zl_engine_t *e, zl_status_t *s);
/** Platform hook for fault accounting (abort handlers, stack overflow, ...). */
void zl_engine_note_fault(zl_engine_t *e);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_ZL_ENGINE_H */
