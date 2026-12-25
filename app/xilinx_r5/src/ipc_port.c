/**
 * @file ipc_port.c
 * @brief R5 glue for the portable IPC benchmark server (second RPMsg endpoint).
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 *
 * Shared-memory methods are reported unavailable until board addresses are verified and wired in
 * map_shm(); nothing here invents an address.
 */
#include <stdio.h>
#include <string.h>

#include "zion_rpu_app.h"
#include "zion/rpu/zp_server.h"
#include "zion_rpu_board.h"

static zp_server_t s_ipc;

static uint64_t p_now(void *c)
{
    (void)c;
    return zr_now_us();
}

static int p_send(void *c, const uint8_t *b, size_t n)
{
    (void)c;
    return zr_bench_send(b, n);
}

static int p_recv(void *c, uint8_t *b, size_t cap)
{
    (void)c;
    return zr_bench_recv(b, cap);
}

static void p_log(void *c, int level, const char *msg)
{
    (void)c;
    (void)level;
    zr_log(ZL_SEV_INFO, msg);
}

static void p_caps(void *c, uint32_t method, zp_method_caps_t *out)
{
    (void)c;
    memset(out, 0, sizeof(*out));
    switch (method) {
    case ZP_METHOD_RPMSG:
        out->available = true;
        out->max_payload = 496u - ZP_HDR_SIZE;
        break;
    case ZP_METHOD_IPI_IRQ:
    case ZP_METHOD_IPI_POLL:
        (void)snprintf(out->reason, sizeof(out->reason), "R5 IPI backend not wired (ZynqMP IPI BSP API TODO verify)");
        break;
    case ZP_METHOD_IPI_MSG:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "R5 shared ring/IPI doorbell address not configured (TODO verify)");
        break;
    case ZP_METHOD_OCM:
        (void)snprintf(out->reason, sizeof(out->reason), "R5 OCM range not configured (TODO verify TRM/device tree)");
        break;
    case ZP_METHOD_TCM:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "TCM is RPU-local (ATCM 0x0/BTCM 0x20000); no APU access path (TODO verify)");
        break;
    case ZP_METHOD_DDR:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "R5 DDR benchmark carve-out address not configured (TODO verify device tree)");
        break;
    case ZP_METHOD_LIBMETAL:
        (void)snprintf(out->reason, sizeof(out->reason), "libmetal map/IPI not configured on R5 (TODO verify)");
        break;
    case ZP_METHOD_BRAM:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "PL BRAM not present in Zion reference design (projects/zion/ip.list empty)");
        break;
    case ZP_METHOD_AXI_MAILBOX:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "PL AXI Mailbox not present in Zion reference design (no IP/address/IRQ)");
        break;
    case ZP_METHOD_AXIS_FIFO:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "PL AXI Stream FIFO not instantiated in Zion reference design");
        break;
    case ZP_METHOD_AXI_DMA:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "PL AXI DMA not present in Zion reference design (DMA window reserved, CAPS.DMA=0)");
        break;
    default:
        (void)snprintf(out->reason, sizeof(out->reason), "unknown method");
        break;
    }
}

void zr_ipc_init(void)
{
    zp_ports_t ports;
    memset(&ports, 0, sizeof(ports));
    ports.ctx = NULL;
    ports.now_us = p_now;
    ports.send = p_send;
    ports.recv = p_recv;
    ports.log = p_log;
    ports.map_shm = NULL;
    ports.unmap_shm = NULL;
    ports.caps = p_caps;
    ports.ipi_send = NULL;
    ports.ipi_recv = NULL;
    zp_server_init(&s_ipc, &ports);
    zr_log(ZL_SEV_INFO, "ipc bench endpoint " ZP_ENDPOINT_NAME " ready when APU binds");
}

void zr_ipc_poll(void)
{
    zp_server_poll(&s_ipc);
}
