#include <string.h>
#include "zion/rpu/zp_server.h"

static void caps(zp_server_t *s, zp_method_caps_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s->ports.caps != NULL) {
        s->ports.caps(s->ports.ctx, ZP_METHOD_RPMSG, out);
        return;
    }
    out->available = true;
    out->max_payload = 496u - ZP_HDR_SIZE;
}
static int open_m(zp_server_t *s, uint32_t method)
{
    (void)s;
    (void)method;
    return ZP_OK;
}
static void close_m(zp_server_t *s)
{
    (void)s;
}
static int send_m(zp_server_t *s, const uint8_t *f, uint32_t n)
{
    return (s->ports.send(s->ports.ctx, f, n) == 0) ? ZP_OK : ZP_ERR_IO;
}
static int recv_m(zp_server_t *s, uint8_t *b, uint32_t cap, uint32_t *out_len)
{
    (void)b;
    (void)cap;
    (void)s;
    *out_len = 0u; /* RPMSG data arrives on the control link and is handled there */
    return ZP_OK;
}
const zp_method_ops_t zp_method_rpmsg = {ZP_METHOD_RPMSG, "rpmsg", caps, open_m, close_m, send_m, recv_m};
