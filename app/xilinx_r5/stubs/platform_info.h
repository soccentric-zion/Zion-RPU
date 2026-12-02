/* stub: see README.md */
#ifndef STUB_PLATFORM_INFO_H
#define STUB_PLATFORM_INFO_H
#include "openamp/open_amp.h"
int init_system(void);
void cleanup_system(void);
int platform_init(int argc, char *argv[], void **platform);
struct rpmsg_device *platform_create_rpmsg_vdev(void *platform, unsigned int vdev_index, unsigned int role,
                                               void (*rst_cb)(struct virtio_device *vdev), void *ns_bind_cb);
void platform_release_rpmsg_vdev(struct rpmsg_device *rpdev, void *platform);
void platform_cleanup(void *platform);
#endif
