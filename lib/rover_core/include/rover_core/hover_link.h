#ifndef ROVER_CORE_HOVER_LINK_H
#define ROVER_CORE_HOVER_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rover_core/frame.h"
#include "rover_core/telemetry.h"

/**
 * Hardware-independent side of the hoverboard link (see protocol.h and
 * doc/hover-link.md for the wire format).
 *
 * The Blackpill is the brain, the hoverboard mainboard is the ESC. Every
 * control tick the Blackpill sends TC_HOVER_DRIVE (enable + per-side command);
 * the hoverboard answers with TM_HOVER_FB every 20 ms. This module:
 *   - encodes TC_HOVER_DRIVE,
 *   - decodes TM_HOVER_FB from a raw byte stream (any chunking),
 *   - tracks link health (no feedback within `timeout_ms` -> link down),
 *   - unwraps the hoverboard's modulo-9000 hall counters into 32-bit totals.
 *
 * No HAL, no RTOS: the target-side hover_service owns the UART and the clock.
 */

typedef struct {
    uint8_t  flags;     /* HOVER_FB_F_* */
    uint8_t  err_l;
    uint8_t  err_r;
    int16_t  speed_l;   /* rpm, + = forward */
    int16_t  speed_r;
    uint16_t odom_l;    /* raw, modulo HOVER_ODOM_MODULO */
    uint16_t odom_r;
    uint16_t bat_cv;    /* V x100 */
    int16_t  temp_dc;   /* degC x10 */
    int16_t  curr_l;    /* A x100 */
    int16_t  curr_r;
    uint8_t  rx_count;
} hover_feedback_t;

typedef struct {
    frame_decoder_t  dec;
    hover_feedback_t fb;          /* last valid feedback               */
    bool             have_fb;     /* at least one valid frame received */
    bool             link_ok;     /* fresh feedback within timeout     */
    uint32_t         last_fb_ms;
    uint32_t         timeout_ms;

    /* odometry unwrap */
    bool     odom_init;
    uint16_t odom_prev_l;
    uint16_t odom_prev_r;
    int32_t  odom_total_l;        /* cumulative hall ticks since boot */
    int32_t  odom_total_r;

    /* diagnostics */
    uint32_t fb_count;            /* valid TM_HOVER_FB frames            */
    uint32_t bad_count;           /* CRC-valid frames with wrong op/len  */
} hover_link_t;

void hover_link_init(hover_link_t *h, uint32_t timeout_ms);

/**
 * Encode a TC_HOVER_DRIVE frame into `out`. `left`/`right` are normalised
 * throttles in [-1, 1] (clamped). Returns the frame length, or 0 if `out` is
 * too small.
 */
size_t hover_link_encode_drive(uint8_t *out, size_t cap, bool enable, float left, float right);

/** Feed one received byte. Returns true when a valid TM_HOVER_FB was accepted. */
bool hover_link_feed(hover_link_t *h, uint8_t b, uint32_t now_ms);

/** Re-evaluate link health. Call once per control tick. */
void hover_link_tick(hover_link_t *h, uint32_t now_ms);

/**
 * Append the hoverboard fields to TM_STATE (see protocol.md):
 *   u8 link_ok, u8 flags, u8 err (err_l | err_r << 4),
 *   i16 speed_l, i16 speed_r, i32 odom_l, i32 odom_r, u16 bat_cv, i16 temp_dc
 * When the link is down, flags/err/speed read 0 (stale values are not
 * reported as live); odometry totals and the last bat/temp are kept.
 */
void hover_link_publish(const hover_link_t *h, tlm_writer_t *w);

#endif /* ROVER_CORE_HOVER_LINK_H */
