/**
 * @file zl_link.c
 * @brief Link liveness state machine.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#include "zion/rpu/zl_link.h"

#include <string.h>

static bool set_state(zl_link_t *l, zl_link_state_t s)
{
    if (l->state == s) {
        return false;
    }
    l->state = s;
    l->transitions++;
    return true;
}

static void restart_window(zl_link_t *l, uint64_t now_ms)
{
    l->consecutive_miss = 0;
    l->deadline_ms = now_ms + l->period_ms;
}

void zl_link_init(zl_link_t *l, uint32_t period_ms, uint8_t miss_threshold)
{
    memset(l, 0, sizeof(*l));
    l->state = ZL_LINK_DOWN;
    l->period_ms = (period_ms == 0u) ? 1u : period_ms;
    l->miss_threshold = (miss_threshold == 0u) ? 1u : miss_threshold;
}

void zl_link_reconfigure(zl_link_t *l, uint64_t now_ms, uint32_t period_ms, uint8_t miss_threshold)
{
    if (period_ms != 0u) {
        l->period_ms = period_ms;
    }
    if (miss_threshold != 0u) {
        l->miss_threshold = miss_threshold;
    }
    if (l->state != ZL_LINK_DOWN) {
        restart_window(l, now_ms);
    }
}

bool zl_link_start(zl_link_t *l, uint64_t now_ms)
{
    l->have_peer_seq = false;
    restart_window(l, now_ms);
    return set_state(l, ZL_LINK_HANDSHAKE);
}

bool zl_link_stop(zl_link_t *l)
{
    return set_state(l, ZL_LINK_DOWN);
}

bool zl_link_on_rx(zl_link_t *l, uint64_t now_ms)
{
    bool changed = false;
    if (l->state == ZL_LINK_DOWN) {
        return false;
    }
    l->rx_count++;
    restart_window(l, now_ms);
    switch (l->state) {
    case ZL_LINK_HANDSHAKE:
    case ZL_LINK_DEGRADED:
        changed = set_state(l, ZL_LINK_UP);
        break;
    case ZL_LINK_LOST:
        l->have_peer_seq = false;
        changed = set_state(l, ZL_LINK_HANDSHAKE);
        break;
    default:
        break;
    }
    return changed;
}

void zl_link_note_seq(zl_link_t *l, uint32_t seq)
{
    if (l->have_peer_seq && seq != (uint32_t)(l->peer_last_seq + 1u)) {
        l->seq_gaps++;
    }
    l->peer_last_seq = seq;
    l->have_peer_seq = true;
}

bool zl_link_note_boot(zl_link_t *l, uint32_t boot_id)
{
    bool restarted = l->have_peer_boot && (l->peer_boot_id != boot_id);
    if (restarted) {
        l->peer_restarts++;
        l->have_peer_seq = false;
    }
    l->peer_boot_id = boot_id;
    l->have_peer_boot = true;
    return restarted;
}

bool zl_link_on_goodbye(zl_link_t *l, uint64_t now_ms)
{
    if (l->state == ZL_LINK_DOWN) {
        return false;
    }
    l->rx_count++;
    l->have_peer_seq = false;
    restart_window(l, now_ms);
    return set_state(l, ZL_LINK_HANDSHAKE);
}

bool zl_link_tick(zl_link_t *l, uint64_t now_ms)
{
    bool changed = false;
    if (l->state == ZL_LINK_DOWN) {
        return false;
    }
    while (now_ms >= l->deadline_ms) {
        l->consecutive_miss++;
        l->total_miss++;
        l->deadline_ms += l->period_ms;
    }
    if (l->consecutive_miss >= l->miss_threshold) {
        changed = set_state(l, ZL_LINK_LOST);
    } else if (l->consecutive_miss > 0u && l->state == ZL_LINK_UP) {
        changed = set_state(l, ZL_LINK_DEGRADED);
    }
    return changed;
}
