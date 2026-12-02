/**
 * @file zl_cfg.c
 * @brief Run-time configuration with range validation.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#include "zion/rpu/zl_cfg.h"

void zl_cfg_defaults(zl_cfg_t *c)
{
    c->heartbeat_period_ms = 1000u;
    c->miss_threshold = 3u;
    c->io_period_us = 1000u;
    c->io_report_period_ms = 50u;
}

zl_result_t zl_cfg_apply(zl_cfg_t *c, const zl_set_config_t *r)
{
    if (r->heartbeat_period_ms != 0u &&
        (r->heartbeat_period_ms < ZL_HB_PERIOD_MIN_MS || r->heartbeat_period_ms > ZL_HB_PERIOD_MAX_MS)) {
        return ZL_RES_BAD_ARGUMENT;
    }
    if (r->miss_threshold != 0u && (r->miss_threshold < ZL_MISS_MIN || r->miss_threshold > ZL_MISS_MAX)) {
        return ZL_RES_BAD_ARGUMENT;
    }
    if (r->io_period_us != 0u && (r->io_period_us < ZL_IO_PERIOD_MIN_US || r->io_period_us > ZL_IO_PERIOD_MAX_US)) {
        return ZL_RES_BAD_ARGUMENT;
    }
    if (r->io_report_period_ms != 0u &&
        (r->io_report_period_ms < ZL_IO_REPORT_MIN_MS || r->io_report_period_ms > ZL_IO_REPORT_MAX_MS)) {
        return ZL_RES_BAD_ARGUMENT;
    }
    if (r->heartbeat_period_ms != 0u) {
        c->heartbeat_period_ms = r->heartbeat_period_ms;
    }
    if (r->miss_threshold != 0u) {
        c->miss_threshold = r->miss_threshold;
    }
    if (r->io_period_us != 0u) {
        c->io_period_us = r->io_period_us;
    }
    if (r->io_report_period_ms != 0u) {
        c->io_report_period_ms = r->io_report_period_ms;
    }
    return ZL_RES_OK;
}
