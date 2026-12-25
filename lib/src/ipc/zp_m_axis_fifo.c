#include "zion/rpu/zp_server.h"
static void caps(zp_server_t *s, zp_method_caps_t *out)
{
    (void)s;
    zp_unavailable_caps(
        "PL AXI Stream FIFO not instantiated in Zion reference design (axis_fifo in catalog but not in projects/zion)",
        out);
}
static int open_m(zp_server_t *s, uint32_t method)
{
    (void)s;
    (void)method;
    return ZP_ERR_UNAVAILABLE;
}
static void close_m(zp_server_t *s)
{
    (void)s;
}
static int send_m(zp_server_t *s, const uint8_t *f, uint32_t n)
{
    (void)s;
    (void)f;
    (void)n;
    return ZP_ERR_UNAVAILABLE;
}
static int recv_m(zp_server_t *s, uint8_t *b, uint32_t cap, uint32_t *out_len)
{
    (void)s;
    (void)b;
    (void)cap;
    *out_len = 0u;
    return ZP_ERR_UNAVAILABLE;
}
const zp_method_ops_t zp_method_axis_fifo = {ZP_METHOD_AXIS_FIFO, "axis-fifo", caps, open_m, close_m, send_m, recv_m};
