/**
 * @file rpmsg_port.c
 * @brief OpenAMP RPMsg transport for the "zion-link" endpoint (RPU side, remote role).
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 *
 * Builds on the platform glue that ships with AMD's embeddedsw openamp example for the matching BSP
 * release (platform_info.c, zynqmp_r5_a53_rproc.c, helper.c): init_system(), platform_init(),
 * platform_create_rpmsg_vdev(), platform_cleanup(). See doc/bringup-kv260.md for the import step.
 *
 * Threading: every function here is called from the single link task. The endpoint callback runs
 * inside remoteproc_get_notification() on that same task, so the RX ring needs no locking.
 *
 * Wake-up: this version polls the virtqueues every few milliseconds instead of sleeping on the IPI.
 * Heartbeat and control traffic tolerate that latency; the hard real-time I/O runs in its own task.
 */
#include <string.h>

#include "FreeRTOS.h"
#include "openamp/open_amp.h"
#include "openamp/remoteproc.h"
#include "platform_info.h"
#include "task.h"
#include "zion_rpu_app.h"
#include "zion_rpu_board.h"
#include "zion/rpu/zp_proto.h"

#define RX_SLOTS 8u

typedef struct {
    uint16_t len;
    uint8_t data[ZL_MAX_WIRE_BYTES];
} rx_slot_t;

static struct rpmsg_device *s_rpdev;
static struct rpmsg_endpoint s_ept;
static void *s_platform;
static volatile int s_unbound;
static int s_ept_created;

static rx_slot_t s_rx[RX_SLOTS];
static unsigned s_rx_head, s_rx_tail;

/* Second endpoint: benchmark control/data channel (zion-bench). */
#define BENCH_RX_SLOTS 8u
typedef struct {
    uint16_t len;
    uint8_t data[512];
} bench_slot_t;
static struct rpmsg_endpoint s_bench_ept;
static int s_bench_created;
static bench_slot_t s_bench_rx[BENCH_RX_SLOTS];
static unsigned s_bench_head, s_bench_tail;

static int bench_cb(struct rpmsg_endpoint *ept, void *data, size_t len, uint32_t src, void *priv)
{
    (void)priv;
    if (ept != NULL) {
        ept->dest_addr = src;
    }
    if (len == 0u || len > 512u) {
        return RPMSG_SUCCESS;
    }
    if ((s_bench_head - s_bench_tail) >= BENCH_RX_SLOTS) {
        return RPMSG_SUCCESS;
    }
    bench_slot_t *slot = &s_bench_rx[s_bench_head % BENCH_RX_SLOTS];
    memcpy(slot->data, data, len);
    slot->len = (uint16_t)len;
    s_bench_head++;
    return RPMSG_SUCCESS;
}

static int ept_cb(struct rpmsg_endpoint *ept, void *data, size_t len, uint32_t src, void *priv)
{
    (void)ept;
    (void)src;
    (void)priv;
    if (len == 0u || len > ZL_MAX_WIRE_BYTES) {
        return RPMSG_SUCCESS; /* drop; the engine counts nothing it never sees */
    }
    if ((s_rx_head - s_rx_tail) >= RX_SLOTS) {
        return RPMSG_SUCCESS; /* ring full: drop the newest, the link's retry logic copes */
    }
    rx_slot_t *s = &s_rx[s_rx_head % RX_SLOTS];
    memcpy(s->data, data, len);
    s->len = (uint16_t)len;
    s_rx_head++;
    return RPMSG_SUCCESS;
}

static void ept_unbind(struct rpmsg_endpoint *ept)
{
    (void)ept;
    s_unbound = 1;
}

int zr_rpmsg_init(void)
{
    char *argv[1] = {(char *)"zion-rpu"};

    /* AMD's platform_init() already calls init_system(); platform_cleanup() calls
     * cleanup_system(), so do not call either of them again here. */
    if (platform_init(1, argv, &s_platform) != 0) {
        s_platform = NULL;
        return -2;
    }
    s_rpdev = platform_create_rpmsg_vdev(s_platform, 0, VIRTIO_DEV_DEVICE, NULL, NULL);
    if (s_rpdev == NULL) {
        platform_cleanup(s_platform);
        s_platform = NULL;
        return -3;
    }
    /* Fixed local address; the destination is learned from the first message the APU sends. */
    if (rpmsg_create_ept(&s_ept, s_rpdev, ZION_RPU_EPT_NAME, ZION_RPU_EPT_ADDR, RPMSG_ADDR_ANY, ept_cb, ept_unbind) !=
        0) {
        platform_release_rpmsg_vdev(s_rpdev, s_platform);
        s_rpdev = NULL;
        platform_cleanup(s_platform);
        s_platform = NULL;
        return -4;
    }
    s_ept_created = 1;
    /* Second endpoint for the IPC benchmark app. Address 1026 is TODO(verify) on target. */
    if (rpmsg_create_ept(&s_bench_ept, s_rpdev, ZP_ENDPOINT_NAME, ZP_RPU_EPT_ADDR, RPMSG_ADDR_ANY, bench_cb, NULL) ==
        0) {
        s_bench_created = 1;
    }
    return 0;
}

int zr_rpmsg_is_ready(void)
{
    return s_ept_created && is_rpmsg_ept_ready(&s_ept);
}

int zr_rpmsg_wait_ready(uint32_t timeout_ms)
{
    uint32_t waited = 0;
    while (!zr_rpmsg_is_ready() && waited < timeout_ms) {
        zr_rpmsg_service(5u);
        waited += 5u;
    }
    return zr_rpmsg_is_ready();
}

void zr_rpmsg_service(uint32_t timeout_ms)
{
    if (s_platform != NULL) {
        (void)remoteproc_get_notification((struct remoteproc *)s_platform, RSC_NOTIFY_ID_ANY);
    }
    if (s_unbound) {
        /* the host tore the endpoint down: accept a new peer address on its next message */
        s_ept.dest_addr = RPMSG_ADDR_ANY;
        s_unbound = 0;
    }
    if (timeout_ms != 0u) {
        const TickType_t t = pdMS_TO_TICKS(timeout_ms);
        vTaskDelay(t == 0u ? 1u : t);
    }
}

int zr_rpmsg_send(const uint8_t *buf, size_t len)
{
    if (!zr_rpmsg_is_ready() || len == 0u || len > ZL_MAX_WIRE_BYTES) {
        return -1;
    }
    return (rpmsg_send(&s_ept, buf, (int)len) >= 0) ? 0 : -1;
}

int zr_rpmsg_recv(uint8_t *buf, size_t cap)
{
    if (s_rx_tail == s_rx_head) {
        return 0;
    }
    rx_slot_t *s = &s_rx[s_rx_tail % RX_SLOTS];
    const size_t n = (s->len < cap) ? s->len : cap;
    memcpy(buf, s->data, n);
    s_rx_tail++;
    return (int)n;
}

/** Forget the peer address so a restarted APU (new endpoint address) is accepted again. */
void zr_rpmsg_forget_peer(void)
{
    if (s_ept_created) {
        s_ept.dest_addr = RPMSG_ADDR_ANY;
    }
    if (s_bench_created) {
        s_bench_ept.dest_addr = RPMSG_ADDR_ANY;
    }
}

int zr_bench_is_ready(void)
{
    return s_bench_created && is_rpmsg_ept_ready(&s_bench_ept);
}

int zr_bench_send(const uint8_t *buf, size_t len)
{
    if (!zr_bench_is_ready() || len == 0u || len > 512u) {
        return -1;
    }
    return (rpmsg_send(&s_bench_ept, buf, (int)len) >= 0) ? 0 : -1;
}

int zr_bench_recv(uint8_t *buf, size_t cap)
{
    if (s_bench_tail == s_bench_head) {
        return 0;
    }
    bench_slot_t *slot = &s_bench_rx[s_bench_tail % BENCH_RX_SLOTS];
    const size_t n = (slot->len < cap) ? slot->len : cap;
    memcpy(buf, slot->data, n);
    s_bench_tail++;
    return (int)n;
}

void zr_rpmsg_deinit(void)
{
    if (s_bench_created) {
        rpmsg_destroy_ept(&s_bench_ept);
        s_bench_created = 0;
    }
    if (s_ept_created) {
        rpmsg_destroy_ept(&s_ept);
        s_ept_created = 0;
    }
    if (s_rpdev != NULL) {
        platform_release_rpmsg_vdev(s_rpdev, s_platform);
        s_rpdev = NULL;
    }
    if (s_platform != NULL) {
        platform_cleanup(s_platform);
        s_platform = NULL;
    }
}
