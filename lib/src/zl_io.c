/**
 * @file zl_io.c
 * @brief Real-time I/O sampler.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#include "zion/rpu/zl_io.h"

#include <string.h>

void zl_io_init(zl_io_t *io, const zl_io_cfg_t *cfg, uint32_t period_us)
{
    memset(io, 0, sizeof(*io));
    io->cfg = *cfg;
    if (io->cfg.debounce_samples == 0u) {
        io->cfg.debounce_samples = 1u;
    }
    io->period_us = (period_us == 0u) ? 1u : period_us;
}

void zl_io_set_period(zl_io_t *io, uint32_t period_us)
{
    if (period_us != 0u) {
        io->period_us = period_us;
        io->have_prev = false; /* do not count the period change itself as jitter */
    }
}

static void track_timing(zl_io_t *io, uint64_t now_us)
{
    if (io->have_prev) {
        uint64_t delta = now_us - io->prev_ts_us;
        uint64_t err = (delta > io->period_us) ? (delta - io->period_us) : (io->period_us - delta);
        if (err > io->jitter_max_us) {
            io->jitter_max_us = (err > UINT32_MAX) ? UINT32_MAX : (uint32_t)err;
        }
        if (delta >= 2u * (uint64_t)io->period_us) {
            io->overruns++;
        }
    }
    io->prev_ts_us = now_us;
    io->have_prev = true;
}

uint32_t zl_io_sample(zl_io_t *io, uint64_t now_us, uint32_t raw_inputs)
{
    uint32_t changed = 0u;
    uint32_t diff;
    uint32_t pin;

    track_timing(io, now_us);
    io->samples++;
    raw_inputs &= io->cfg.input_mask;
    diff = raw_inputs ^ io->stable;

    for (pin = 0u; pin < 32u; pin++) {
        uint32_t bit = 1u << pin;
        if ((io->cfg.input_mask & bit) == 0u) {
            continue;
        }
        if ((diff & bit) != 0u) {
            if (io->count[pin] < 255u) {
                io->count[pin]++;
            }
            if (io->count[pin] >= io->cfg.debounce_samples) {
                io->stable = (io->stable & ~bit) | (raw_inputs & bit);
                io->count[pin] = 0u;
                changed |= bit;
            }
        } else {
            io->count[pin] = 0u;
        }
    }
    io->last_raw = raw_inputs;
    io->edges |= changed;
    return changed;
}

uint32_t zl_io_take_edges(zl_io_t *io)
{
    uint32_t e = io->edges;
    io->edges = 0u;
    return e;
}

bool zl_io_has_edges(const zl_io_t *io)
{
    return io->edges != 0u;
}

zl_result_t zl_io_set_output(zl_io_t *io, uint32_t mask, uint32_t value, uint32_t *new_outputs)
{
    if ((mask & ~io->cfg.writable_mask) != 0u) {
        return ZL_RES_NOT_PERMITTED;
    }
    *new_outputs = (io->outputs & ~mask) | (value & mask);
    io->outputs = *new_outputs;
    return ZL_RES_OK;
}

void zl_io_make_sample(zl_io_t *io, uint64_t now_us, zl_io_sample_t *out)
{
    out->ts_us = now_us;
    out->inputs = io->stable;
    out->outputs = io->outputs;
    out->edges = zl_io_take_edges(io);
    out->sample_seq = io->sample_seq++;
}
