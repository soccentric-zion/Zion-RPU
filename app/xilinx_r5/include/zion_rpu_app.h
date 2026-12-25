/**
 * @file zion_rpu_app.h
 * @brief Internal interfaces between the R5 port's translation units.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#ifndef ZION_RPU_APP_H
#define ZION_RPU_APP_H

#include <stddef.h>
#include <stdint.h>

#include "zion/rpu/zl_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- console log (UART via xil_printf), safe from any task ------------------------------- */
void zr_log_init(void);
void zr_log(zl_severity_t sev, const char *msg);

/* ---- GPIO --------------------------------------------------------------------------------- */
int zr_gpio_init(void);
uint32_t zr_gpio_read(void);
void zr_gpio_write(uint32_t mask, uint32_t value);
uint32_t zr_gpio_input_mask(void);
uint32_t zr_gpio_output_mask(void);

/* ---- RPMsg transport ---------------------------------------------------------------------- */
/** Bring up OpenAMP and the "zion-link" endpoint. @return 0 on success. */
int zr_rpmsg_init(void);
/** Block until the host binds the endpoint (or @p timeout_ms elapses). @return 1 if ready. */
int zr_rpmsg_wait_ready(uint32_t timeout_ms);
int zr_rpmsg_is_ready(void);
/** Wait for an IPI notification or @p timeout_ms, then service the virtqueues. */
void zr_rpmsg_service(uint32_t timeout_ms);
int zr_rpmsg_send(const uint8_t *buf, size_t len);
int zr_rpmsg_recv(uint8_t *buf, size_t cap);
void zr_rpmsg_deinit(void);

/* ---- IPC benchmark service (second RPMsg endpoint "zion-bench") --------------------------- */
int zr_bench_is_ready(void);
int zr_bench_send(const uint8_t *buf, size_t len);
int zr_bench_recv(uint8_t *buf, size_t cap);

/* ---- IPC benchmark server glue (ipc_port.c) ----------------------------------------------- */
void zr_ipc_init(void);
void zr_ipc_poll(void);
uint64_t zr_now_us(void);

/* ---- faults ------------------------------------------------------------------------------- */
typedef struct {
    uint32_t magic;
    uint32_t kind; /* 1 data abort, 2 prefetch abort, 3 undefined instr, 4 stack overflow, 5 malloc fail */
    uint32_t dfsr, dfar, ifsr, ifar;
    uint32_t lr, spsr;
    uint32_t count;
    char task[16];
} zr_fault_record_t;

void zr_fault_init(void);
/** @return previous-boot fault record if one is valid, else NULL. */
const zr_fault_record_t *zr_fault_previous(void);
uint32_t zr_fault_count(void);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_APP_H */
