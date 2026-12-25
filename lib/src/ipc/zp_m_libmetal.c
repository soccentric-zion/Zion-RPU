#include <stdio.h>
#include <string.h>
#include "zion/rpu/zp_server.h"

static void caps(zp_server_t *s, zp_method_caps_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s->ports.caps != NULL) {
        s->ports.caps(s->ports.ctx, ZP_METHOD_LIBMETAL, out);
        if (!out->available && out->reason[0] == '\0') {
            (void)snprintf(out->reason, sizeof(out->reason),
                           "libmetal mapping/IPI not configured (UIO/device-tree TODO verify)");
        }
        return;
    }
    out->available = false;
    (void)snprintf(out->reason, sizeof(out->reason),
                   "libmetal mapping/IPI not configured (UIO/device-tree TODO verify)");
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
    return zp_shm_method_send(s, f, n);
}
static int recv_m(zp_server_t *s, uint8_t *b, uint32_t cap, uint32_t *out_len)
{
    return zp_shm_method_recv(s, b, cap, out_len);
}
const zp_method_ops_t zp_method_libmetal = {ZP_METHOD_LIBMETAL, "libmetal", caps, open_m, close_m, send_m, recv_m};
