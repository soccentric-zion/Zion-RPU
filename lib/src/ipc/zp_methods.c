/**
 * @file zp_methods.c
 * @brief Method plugin registry for the RPU IPC benchmark server.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#include <stdio.h>
#include <string.h>

#include "zion/rpu/zp_server.h"

extern const zp_method_ops_t zp_method_ipi_irq;
extern const zp_method_ops_t zp_method_ipi_poll;
extern const zp_method_ops_t zp_method_ipi_msg;
extern const zp_method_ops_t zp_method_ocm;
extern const zp_method_ops_t zp_method_tcm;
extern const zp_method_ops_t zp_method_ddr;
extern const zp_method_ops_t zp_method_rpmsg;
extern const zp_method_ops_t zp_method_libmetal;
extern const zp_method_ops_t zp_method_bram;
extern const zp_method_ops_t zp_method_axi_mailbox;
extern const zp_method_ops_t zp_method_axis_fifo;
extern const zp_method_ops_t zp_method_axi_dma;

static const zp_method_ops_t *const s_methods[] = {
    &zp_method_ipi_irq, &zp_method_ipi_poll,    &zp_method_ipi_msg,   &zp_method_ocm,
    &zp_method_tcm,     &zp_method_ddr,         &zp_method_rpmsg,     &zp_method_libmetal,
    &zp_method_bram,    &zp_method_axi_mailbox, &zp_method_axis_fifo, &zp_method_axi_dma,
};

uint32_t zp_method_count(void)
{
    return (uint32_t)(sizeof(s_methods) / sizeof(s_methods[0]));
}

const zp_method_ops_t *zp_method_at(uint32_t index)
{
    if (index >= zp_method_count()) {
        return NULL;
    }
    return s_methods[index];
}

const zp_method_ops_t *zp_method_find(uint32_t id)
{
    uint32_t i;
    for (i = 0; i < zp_method_count(); ++i) {
        if (s_methods[i]->id == id) {
            return s_methods[i];
        }
    }
    return NULL;
}

void zp_unavailable_caps(const char *reason, zp_method_caps_t *out)
{
    memset(out, 0, sizeof(*out));
    out->available = false;
    out->max_payload = 0u;
    if (reason != NULL) {
        (void)snprintf(out->reason, sizeof(out->reason), "%s", reason);
    }
}

void zp_shm_method_caps(zp_server_t *s, uint32_t method, zp_method_caps_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s->ports.caps != NULL) {
        s->ports.caps(s->ports.ctx, method, out);
    } else {
        out->available = (s->ports.map_shm != NULL);
        out->max_payload = ZP_MAX_PAYLOAD;
        if (!out->available) {
            (void)snprintf(out->reason, sizeof(out->reason),
                           "no shared-memory mapping provided by platform (TODO verify address)");
        }
    }
    if (out->max_payload == 0u) {
        out->max_payload = ZP_MAX_PAYLOAD;
    }
    if (out->max_payload > ZP_MAX_PAYLOAD) {
        out->max_payload = ZP_MAX_PAYLOAD;
    }
}

int zp_shm_method_open(zp_server_t *s, uint32_t method)
{
    void *p = NULL;
    int rc;
    if (s->ports.map_shm == NULL) {
        return ZP_ERR_UNAVAILABLE;
    }
    rc = s->ports.map_shm(s->ports.ctx, method, ZP_SHM_REGION_SIZE, &p);
    if (rc != 0 || p == NULL) {
        return ZP_ERR_UNAVAILABLE;
    }
    s->shm = (zp_shm_t *)p;
    s->shm_ptr = p;
    s->shm_method = method;
    s->shm_size = ZP_SHM_REGION_SIZE;
    if (s->shm->magic != ZP_SHM_MAGIC || s->shm->version != ZP_VERSION || s->shm->method != method) {
        zp_shm_init(s->shm, method);
    }
    return ZP_OK;
}

void zp_shm_method_close(zp_server_t *s)
{
    if (s->ports.unmap_shm != NULL && s->shm_ptr != NULL) {
        s->ports.unmap_shm(s->ports.ctx, s->shm_method, s->shm_ptr, s->shm_size);
    }
    s->shm = NULL;
    s->shm_ptr = NULL;
    s->shm_size = 0u;
}

int zp_shm_method_send(zp_server_t *s, const uint8_t *frame, uint32_t len)
{
    if (s->shm == NULL) {
        return ZP_ERR_STATE;
    }
    return (zp_shm_push(s->shm, 1, frame, len) == 0) ? ZP_OK : ZP_ERR_IO;
}

int zp_shm_method_recv(zp_server_t *s, uint8_t *buf, uint32_t cap, uint32_t *out_len)
{
    int n;
    if (s->shm == NULL) {
        return ZP_ERR_STATE;
    }
    n = zp_shm_pop(s->shm, 0, buf, cap);
    if (n < 0) {
        return ZP_ERR_CORRUPT;
    }
    if (n == 0) {
        *out_len = 0u;
        return ZP_OK;
    }
    *out_len = (uint32_t)n;
    return ZP_OK;
}
