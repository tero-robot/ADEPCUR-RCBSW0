#ifndef ROVER_CORE_PROTOCOL_H
#define ROVER_CORE_PROTOCOL_H

/**
 * Rover application protocol: opcodes and field encodings.
 *
 * This rides on top of the `simpleprotocol` framing (see frame.h), which is
 * wire-compatible with https://github.com/nhorro/simpleprotocol so existing
 * ground-control tooling can be reused. Inside a frame the payload is:
 *
 *     payload[0]      = opcode (one of the TC_/TM_ values below)
 *     payload[1..]    = opcode-specific fields, little-endian
 *
 * Keep these values and layouts stable, or bump ROVER_FW_VERSION when they
 * change, so ground stations stay in sync.
 */

/* ---- Telecommands (uplink: ground -> rover) ---------------------------- */
#define TC_LED          0x01  /* fields: u8 state (0 = off, 1 = on)         */
#define TC_ARM          0x02  /* fields: u8 state (0 = disarm, 1 = arm)     */
#define TC_SET_THROTTLE 0x03  /* fields: i16 left, i16 right (see scaling)  */
#define TC_LINK_MASK    0x04  /* fields: u8 state (1 = ignore TC_ARM(1) and
                               * TC_SET_THROTTLE from the other ground links,
                               * 0 = accept them again). Only from the master
                               * link (the ESP32-S3 on the Blue Pill). Lapses
                               * UPLINK_MASK_HOLD_MS after the last one, so it
                               * must be repeated. Since 0.2.1. */
#define TC_BOOT_ENTER   0x20  /* fields: u32 key = BOOT_ENTER_KEY. Resets into
                               * the ADEPCUR-BOOT bootloader for a firmware
                               * update (USE_BOOTLOADER builds). No reply: the
                               * chip resets; talk to the bootloader next. */
#define BOOT_ENTER_KEY  0xB007ADE0u  /* guards against a stray/garbled frame */
#define TC_HOVER_BRIDGE 0x30  /* fields: u32 key = BOOT_ENTER_KEY. USE_HOVERBOARD
                               * builds: disarm and turn the Blackpill into a raw
                               * byte bridge ground UART <-> hoverboard UART, so
                               * the ESP32 can talk to the hoverboard's bootloader.
                               * Ends (with a reset) after HOVER_BRIDGE_IDLE_MS of
                               * no bytes from the ground side. No reply. */

/* ---- Telemetry (downlink: rover -> ground) ----------------------------- */
#define TM_STATE        0x80  /* combined housekeeping + service state      */

/**
 * TM_STATE payload layout (all little-endian):
 *
 *   offset  size  field            source
 *   ------  ----  ---------------  ----------------------------------------
 *     0      1    opcode (0x80)    downlink
 *     1      4    OBT (u32, secs)  downlink (seconds since boot)
 *     5      1    last_cmd_status  downlink (rover_status_t, 0xFF = none)
 *     6      1    LED (u8 0/1)     sys_service
 *     7      1    ARM (u8 0/1)     motion_service
 *     8      1    failsafe (u8)    motion_service
 *     9      2    throttle_l (i16) motion_service (scaled, see below)
 *    11      2    throttle_r (i16) motion_service
 *
 * USE_HOVERBOARD builds append (hover_service, see hover_link.h):
 *
 *    13      1    hover_link (u8)  1 = TM_HOVER_FB received within timeout
 *    14      1    hover_flags      HOVER_FB_F_* (0 while link down)
 *    15      1    hover_err        err_l | err_r << 4 (0 while link down)
 *    16      2    speed_l (i16)    rpm, + = forward (0 while link down)
 *    18      2    speed_r (i16)
 *    20      4    odom_l (i32)     cumulative hall ticks since Blackpill boot
 *    24      4    odom_r (i32)     (900 ticks per wheel turn)
 *    28      2    bat_cv (u16)     battery V x100 (last known)
 *    30      2    temp_dc (i16)    board degC x10 (last known)
 *
 * Total payload length = 13 bytes (L298N build) or 32 bytes (hoverboard
 * build). Services append their own fields in registration order, so
 * extending telemetry means appending here and bumping the firmware version.
 */
#define TM_STATUS_NONE  0xFF  /* reported before any command has run */

/**
 * Throttle wire scaling: a float in [-1.0, 1.0] is transmitted as an int16 in
 * milli-units [-1000, 1000]. 0.001 resolution, symmetric, fits int16 easily.
 */
#define THROTTLE_SCALE  1000

/* ======================================================================== *
 * Hoverboard link (Blackpill USART2 <-> hoverboard mainboard USART3).
 *
 * A SEPARATE physical link from the ground link above, but the same language:
 * identical simpleprotocol framing and CRC, payload[0] = opcode. The opcode
 * ranges are kept disjoint from the ground link (0x1x / 0x9x) so a frame on
 * the wrong wire is rejected as unknown instead of misread.
 *
 * Mirrored by hand in ADEPCUR-HOVER (Inc/roverlink.h). Full reference:
 * doc/hover-link.md. Change both sides together.
 * ======================================================================== */

/* Blackpill -> hoverboard, sent every control tick (CONTROL_TICK_MS).
 *   off size field
 *    0   1   opcode (0x10)
 *    1   1   flags  (HOVER_DRIVE_F_*)
 *    2   2   left   i16, [-1000, 1000]  (+ = forward)
 *    4   2   right  i16, [-1000, 1000]
 */
#define TC_HOVER_DRIVE        0x10
#define TC_HOVER_DRIVE_LEN    6
#define HOVER_DRIVE_F_ENABLE  0x01  /* 0 = motors de-energised (freewheel) */

/* Hoverboard -> Blackpill, sent every 20 ms.
 *   off size field
 *    0   1   opcode (0x90)
 *    1   1   flags      (HOVER_FB_F_*)
 *    2   1   err_l      u8, FOC z_errCode of the left motor (0 = ok)
 *    3   1   err_r      u8
 *    4   2   speed_l    i16, rpm (+ = forward)
 *    6   2   speed_r    i16, rpm
 *    8   2   odom_l     u16, hall ticks modulo HOVER_ODOM_MODULO (+ = forward)
 *   10   2   odom_r     u16
 *   12   2   bat_cv     u16, battery voltage x100 (V)
 *   14   2   temp_dc    i16, board temperature x10 (degC)
 *   16   2   curr_l     i16, left DC-link current x100 (A)
 *   18   2   curr_r     i16
 *   20   1   rx_count   u8, valid TC_HOVER_DRIVE frames received (wraps)
 */
#define TM_HOVER_FB           0x90
#define TM_HOVER_FB_LEN       21
#define HOVER_FB_F_ENABLED    0x01  /* motors energised                       */
#define HOVER_FB_F_TIMEOUT    0x02  /* hoverboard saw no TC_HOVER_DRIVE lately */
#define HOVER_FB_F_FAULT_L    0x04  /* left motor error (err_l != 0)          */
#define HOVER_FB_F_FAULT_R    0x08  /* right motor error                      */

#define HOVER_ODOM_MODULO     9000  /* hall ticks wrap here (900/rev, 10 rev) */

#endif /* ROVER_CORE_PROTOCOL_H */
