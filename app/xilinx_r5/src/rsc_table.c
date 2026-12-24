/**
 * @file rsc_table.c
 * @brief Resource table read by Linux remoteproc: one rpmsg virtio device with two vrings.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 *
 * The vring addresses must equal the reserved-memory carve-outs in the device tree and the
 * addresses in lscript.ld. They come from zion_rpu_board.h so there is exactly one definition.
 */
#include <stddef.h>
#include <stdint.h>

#include "openamp/open_amp.h"
#include "openamp/remoteproc.h"
#include "openamp/virtio.h"
#include "rsc_table.h"
#include "zion_rpu_board.h"

#define NUM_VRINGS 2u
#define VIRTIO_RPMSG_F_NS 1u /* name-service announcements, bit 0 */

struct zr_resource_table {
    struct resource_table hdr;
    uint32_t offset[1];
    struct fw_rsc_vdev vdev;
    struct fw_rsc_vdev_vring vring0;
    struct fw_rsc_vdev_vring vring1;
} __attribute__((packed, aligned(0x100)));

__attribute__((section(".resource_table"), used)) struct zr_resource_table zr_resources = {
    .hdr = {.ver = 1, .num = 1, .reserved = {0, 0}},
    .offset = {offsetof(struct zr_resource_table, vdev)},
    .vdev = {.type = RSC_VDEV,
             .id = VIRTIO_ID_RPMSG,
             .notifyid = 31,
             .dfeatures = VIRTIO_RPMSG_F_NS,
             .gfeatures = 0,
             .config_len = 0,
             .status = 0,
             .num_of_vrings = NUM_VRINGS,
             .reserved = {0, 0}},
    .vring0 = {.da = ZION_RPU_VRING_TX_ADDR,
               .align = ZION_RPU_VRING_ALIGN,
               .num = ZION_RPU_VRING_NUM_BUFFS,
               .notifyid = ZION_RPU_NOTIFYID_TX,
               .reserved = 0},
    .vring1 = {.da = ZION_RPU_VRING_RX_ADDR,
               .align = ZION_RPU_VRING_ALIGN,
               .num = ZION_RPU_VRING_NUM_BUFFS,
               .notifyid = ZION_RPU_NOTIFYID_RX,
               .reserved = 0},
};

/* Used by AMD's platform_info.c to locate the table. */
void *get_resource_table(int rsc_id, int *len)
{
    (void)rsc_id;
    *len = (int)sizeof(zr_resources);
    return &zr_resources;
}
