/**
 * @file zl_link.h
 * @brief Link liveness state machine (identical logic runs on the APU side).
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 *
 * Down -> Handshake -> Up <-> Degraded -> Lost -> Handshake ...
 *
 * Time is passed in explicitly (milliseconds); the machine owns no timer and no
 * OS primitive, so it is exhaustively unit-testable and shared between the
 * FreeRTOS and host builds.
 *
 * Rules
 *  - zl_link_start(): Down -> Handshake, the miss clock starts.
 *  - zl_link_on_rx(): any valid message from the peer resets the miss counter.
 *      Handshake/Degraded -> Up;  Lost -> Handshake (peer may have rebooted, so
 *      the caller re-sends Hello); Up stays Up.
 *  - zl_link_tick(): each full heartbeat period without a message counts as one
 *      miss. 1..threshold-1 misses => Degraded (Up only), >= threshold => Lost.
 *  - zl_link_stop(): any -> Down.
 */
#ifndef ZION_RPU_ZL_LINK_H
#define ZION_RPU_ZL_LINK_H

#include "zion/rpu/zl_msg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    zl_link_state_t state;
    uint32_t period_ms;
    uint8_t miss_threshold;
    uint64_t deadline_ms; /**< next instant at which a miss is counted */
    uint32_t consecutive_miss;
    uint32_t total_miss;
    uint32_t rx_count;
    uint32_t seq_gaps; /**< heartbeat sequence discontinuities */
    uint32_t peer_last_seq;
    bool have_peer_seq;
    uint32_t peer_boot_id;
    bool have_peer_boot;
    uint32_t peer_restarts;
    uint32_t transitions;
} zl_link_t;

void zl_link_init(zl_link_t *l, uint32_t period_ms, uint8_t miss_threshold);
/** Change period/threshold at run time; restarts the current miss window. */
void zl_link_reconfigure(zl_link_t *l, uint64_t now_ms, uint32_t period_ms, uint8_t miss_threshold);
/** @return true if the state changed. */
bool zl_link_start(zl_link_t *l, uint64_t now_ms);
bool zl_link_stop(zl_link_t *l);
/** Record any valid message from the peer. @return true if the state changed. */
bool zl_link_on_rx(zl_link_t *l, uint64_t now_ms);
/** Record a heartbeat sequence number (gap detection). */
void zl_link_note_seq(zl_link_t *l, uint32_t seq);
/** Record the peer's boot id from Hello/HelloAck. @return true if the peer restarted. */
bool zl_link_note_boot(zl_link_t *l, uint32_t boot_id);
/** Peer announced it is going away: back to Handshake. @return true if the state changed. */
bool zl_link_on_goodbye(zl_link_t *l, uint64_t now_ms);
/** Advance time. @return true if the state changed. */
bool zl_link_tick(zl_link_t *l, uint64_t now_ms);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_ZL_LINK_H */
