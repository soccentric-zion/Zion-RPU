/**
 * @file zl_io.h
 * @brief Real-time I/O sampler: debounce, edge capture, period jitter statistics.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 *
 * Pure logic. The platform's fixed-rate task reads the raw pin levels and calls
 * zl_io_sample() with a microsecond timestamp; the sampler never touches
 * hardware and never allocates.
 */
#ifndef ZION_RPU_ZL_IO_H
#define ZION_RPU_ZL_IO_H

#include "zion/rpu/zl_msg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t input_mask;       /**< pins treated as inputs */
    uint32_t writable_mask;    /**< output pins SetOutput may change */
    uint32_t debounce_samples; /**< consecutive identical samples needed to accept a change (>=1) */
} zl_io_cfg_t;

typedef struct {
    zl_io_cfg_t cfg;
    uint32_t period_us;
    uint32_t stable; /**< debounced input levels */
    uint32_t last_raw;
    uint8_t count[32];
    uint32_t edges; /**< pins changed since the last zl_io_take_edges() */
    uint32_t outputs;
    uint64_t prev_ts_us;
    bool have_prev;
    uint32_t sample_seq;
    uint32_t jitter_max_us;
    uint32_t overruns;
    uint64_t samples;
} zl_io_t;

void zl_io_init(zl_io_t *io, const zl_io_cfg_t *cfg, uint32_t period_us);
void zl_io_set_period(zl_io_t *io, uint32_t period_us);

/**
 * Feed one sample.
 * @return mask of pins whose debounced level changed on this call (0 if none).
 */
uint32_t zl_io_sample(zl_io_t *io, uint64_t now_us, uint32_t raw_inputs);

/** Read and clear the accumulated edge mask. */
uint32_t zl_io_take_edges(zl_io_t *io);
bool zl_io_has_edges(const zl_io_t *io);

/**
 * Compute the new output levels for a SetOutput.
 * @param[out] new_outputs levels to drive when the result is ZL_RES_OK.
 * @return ZL_RES_OK, or ZL_RES_NOT_PERMITTED if @p mask touches a non-writable pin.
 */
zl_result_t zl_io_set_output(zl_io_t *io, uint32_t mask, uint32_t value, uint32_t *new_outputs);

/** Build an IoSample message body and advance the sample sequence. */
void zl_io_make_sample(zl_io_t *io, uint64_t now_us, zl_io_sample_t *out);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_ZL_IO_H */
