#include <stdio.h>
#include <string.h>
#include "zion/rpu/zp_server.h"

static void caps(zp_server_t *s, zp_method_caps_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s->ports.caps != NULL) {
        s->ports.caps(s->ports.ctx, ZP_METHOD_IPI_POLL, out);
        return;
    }
    if (s->ports.ipi_send != NULL && s->ports.ipi_recv != NULL) {
        out->available = true;
        out->max_payload = 4u;
        out->flags = ZP_FLAG_POLLED;
    } else {
        out->available = false;
        (void)snprintf(out->reason, sizeof(out->reason),
                       "IPI backend not provided by platform (ZynqMP IPI BSP API TODO verify)");
    }
}
static int open_m(zp_server_t *s, uint32_t method)
{
    zp_method_caps_t c;
    (void)method;
    caps(s, &c);
    return c.available ? ZP_OK : ZP_ERR_UNAVAILABLE;
}
static void close_m(zp_server_t *s)
{
    (void)s;
}
static int send_m(zp_server_t *s, const uint8_t *f, uint32_t n)
{
    if (s->ports.ipi_send == NULL)
        return ZP_ERR_UNAVAILABLE;
    return (s->ports.ipi_send(s->ports.ctx, f, n) == 0) ? ZP_OK : ZP_ERR_IO;
}
static int recv_m(zp_server_t *s, uint8_t *b, uint32_t cap, uint32_t *out_len)
{
    int n;
    if (s->ports.ipi_recv == NULL)
        return ZP_ERR_UNAVAILABLE;
    n = s->ports.ipi_recv(s->ports.ctx, b, cap);
    if (n < 0)
        return ZP_ERR_IO;
    *out_len = (uint32_t)n;
    return ZP_OK;
}
const zp_method_ops_t zp_method_ipi_poll = {ZP_METHOD_IPI_POLL, "ipi-poll", caps, open_m, close_m, send_m, recv_m};
