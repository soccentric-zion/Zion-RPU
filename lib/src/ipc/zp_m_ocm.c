#include "zion/rpu/zp_server.h"
static void caps(zp_server_t *s, zp_method_caps_t *out)
{
    zp_shm_method_caps(s, ZP_METHOD_OCM, out);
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
const zp_method_ops_t zp_method_ocm = {ZP_METHOD_OCM, "ocm", caps, open_m, close_m, send_m, recv_m};
