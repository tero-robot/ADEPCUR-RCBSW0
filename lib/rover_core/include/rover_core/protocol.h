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
 * Total payload length = 13 bytes. Services append their own fields in
 * registration order, so extending telemetry means appending here and
 * bumping the firmware version.
 */
#define TM_STATUS_NONE  0xFF  /* reported before any command has run */

/**
 * Throttle wire scaling: a float in [-1.0, 1.0] is transmitted as an int16 in
 * milli-units [-1000, 1000]. 0.001 resolution, symmetric, fits int16 easily.
 */
#define THROTTLE_SCALE  1000

#endif /* ROVER_CORE_PROTOCOL_H */
