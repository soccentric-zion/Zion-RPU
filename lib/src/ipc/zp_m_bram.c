#include "zion/rpu/zp_server.h"
static void caps(zp_server_t *s, zp_method_caps_t *out)
{
    (void)s;
    zp_unavailable_caps("PL BRAM not present in Zion reference design (projects/zion/ip.list empty; address-map has "
                        "only zion_ctrl/axi_gpio/axi_intc)",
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
const zp_method_ops_t zp_method_bram = {ZP_METHOD_BRAM, "bram", caps, open_m, close_m, send_m, recv_m};
