/* stub: see README.md */
#ifndef STUB_OPENAMP_REMOTEPROC_H
#define STUB_OPENAMP_REMOTEPROC_H
#include <stdint.h>
#define RSC_VDEV 3
#define RSC_NOTIFY_ID_ANY 0xFFFFFFFFu
struct resource_table { uint32_t ver; uint32_t num; uint32_t reserved[2]; };
struct fw_rsc_vdev_vring { uint32_t da; uint32_t align; uint32_t num; uint32_t notifyid; uint32_t reserved; };
struct fw_rsc_vdev {
    uint32_t type; uint32_t id; uint32_t notifyid; uint32_t dfeatures; uint32_t gfeatures;
    uint32_t config_len; uint8_t status; uint8_t num_of_vrings; uint8_t reserved[2];
};
struct remoteproc;
int remoteproc_get_notification(struct remoteproc *rproc, uint32_t notifyid);
#endif
