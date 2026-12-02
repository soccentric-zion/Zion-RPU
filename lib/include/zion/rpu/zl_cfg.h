/**
 * @file zl_cfg.h
 * @brief Run-time configuration with range validation (SetConfig handling).
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#ifndef ZION_RPU_ZL_CFG_H
#define ZION_RPU_ZL_CFG_H

#include "zion/rpu/zl_msg.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZL_HB_PERIOD_MIN_MS 100u
#define ZL_HB_PERIOD_MAX_MS 60000u
#define ZL_MISS_MIN 2u
#define ZL_MISS_MAX 20u
#ifndef ZL_IO_PERIOD_MIN_US
#define ZL_IO_PERIOD_MIN_US 100u /* a port with a slower scheduler tick raises this (the R5 build uses 1000) */
#endif
#define ZL_IO_PERIOD_MAX_US 100000u
#define ZL_IO_REPORT_MIN_MS 10u
#define ZL_IO_REPORT_MAX_MS 10000u
/** An IoSample snapshot is sent at least this often even without edges. */
#define ZL_IO_SNAPSHOT_MS 5000u

typedef struct {
    uint16_t heartbeat_period_ms;
    uint8_t miss_threshold;
    uint32_t io_period_us;
    uint16_t io_report_period_ms;
} zl_cfg_t;

/** Defaults: 1000 ms heartbeat, 3 misses, 1000 us I/O period, 50 ms report limit. */
void zl_cfg_defaults(zl_cfg_t *c);

/**
 * Apply a SetConfig. Fields equal to 0 are left unchanged. The request is
 * validated as a whole first: on any out-of-range field nothing is modified.
 * @return ZL_RES_OK or ZL_RES_BAD_ARGUMENT.
 */
zl_result_t zl_cfg_apply(zl_cfg_t *c, const zl_set_config_t *req);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_ZL_CFG_H */
