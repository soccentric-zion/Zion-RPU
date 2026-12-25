#include <string.h>
#include "zion/rpu/zp_server.h"

static void caps(zp_server_t *s, zp_method_caps_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s->ports.caps != NULL) {
        s->ports.caps(s->ports.ctx, ZP_METHOD_IPI_MSG, out);
        return;
    }
    zp_shm_method_caps(s, ZP_METHOD_IPI_MSG, out);
    if (out->max_payload > 64u)
        out->max_payload = 64u;
    out->flags |= ZP_FLAG_POLLED | ((s->ports.ipi_send != NULL) ? ZP_FLAG_DOORBELL : 0u);
}
static int open_m(zp_server_t *s, uint32_t method)
{
    return zp_shm_method_open(s, method);
}
static void close_m(zp_server_t *s)
{
    zp_shm_method_close(s);
}
static int send_m(zp_server_t *s, const uint8_t *f, uint32_t n)
{
    int rc = zp_shm_method_send(s, f, n);
    if (rc == ZP_OK && s->ports.ipi_send != NULL) {
        const uint8_t ring = 0x5Au;
        (void)s->ports.ipi_send(s->ports.ctx, &ring, 1u); /* doorbell (best effort) */
    }
    return rc;
}
static int recv_m(zp_server_t *s, uint8_t *b, uint32_t cap, uint32_t *out_len)
{
    return zp_shm_method_recv(s, b, cap, out_len);
}
const zp_method_ops_t zp_method_ipi_msg = {ZP_METHOD_IPI_MSG, "ipi-msg", caps, open_m, close_m, send_m, recv_m};
