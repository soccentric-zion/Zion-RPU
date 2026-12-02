/* stub: see README.md */
#ifndef STUB_OPENAMP_OPEN_AMP_H
#define STUB_OPENAMP_OPEN_AMP_H
#include <stddef.h>
#include <stdint.h>
#include "openamp/remoteproc.h"
#include "openamp/virtio.h"
#define RPMSG_SUCCESS 0
#define RPMSG_ADDR_ANY 0xFFFFFFFFu
struct rpmsg_device;
struct rpmsg_endpoint { uint32_t addr; uint32_t dest_addr; };
typedef int (*rpmsg_ept_cb)(struct rpmsg_endpoint *ept, void *data, size_t len, uint32_t src, void *priv);
typedef void (*rpmsg_ns_unbind_cb)(struct rpmsg_endpoint *ept);
int rpmsg_create_ept(struct rpmsg_endpoint *ept, struct rpmsg_device *rdev, const char *name, uint32_t src,
                     uint32_t dest, rpmsg_ept_cb cb, rpmsg_ns_unbind_cb unbind);
void rpmsg_destroy_ept(struct rpmsg_endpoint *ept);
int is_rpmsg_ept_ready(struct rpmsg_endpoint *ept);
int rpmsg_send(struct rpmsg_endpoint *ept, const void *data, int len);
#endif
