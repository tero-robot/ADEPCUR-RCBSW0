#ifndef ROVER_CORE_UPLINK_H
#define ROVER_CORE_UPLINK_H

#include <stdbool.h>
#include <stdint.h>

#include "rover_core/frame.h"
#include "rover_core/link.h"
#include "rover_core/registry.h"

/**
 * Uplink pipeline: raw bytes -> frames -> commands -> service dispatch.
 *
 * It owns LAST_CMD_STATUS (the outcome of the most recently executed command),
 * which the downlink publisher reports as the "CMD" telemetry field. This keeps
 * frame validation and status tracking out of every service.
 *
 * Several physical links ("ports") may carry telecommands (e.g. USART1 to the
 * ESP32-CAM and USART3 to an ESP32-S3 on the Blue Pill). Each port has its OWN
 * frame decoder, so bytes from two UARTs are never mixed into one frame; the
 * decoded commands all go to the same registry and share LAST_CMD_STATUS.
 * Port 0 is the primary link (uplink_feed() is shorthand for it).
 */
#ifndef UPLINK_PORTS
#define UPLINK_PORTS 2
#endif

/** A TC_LINK_MASK(1) stops counting this long after the last one received. */
#ifndef UPLINK_MASK_HOLD_MS
#define UPLINK_MASK_HOLD_MS 3000u
#endif

/**
 * Optional per-port opcode filter: return true to accept `opcode` on that
 * port. A rejected command is not dispatched and reports ROVER_ERR_UNKNOWN_CMD
 * (e.g. maintenance commands that only make sense on the primary link).
 */
typedef bool (*uplink_filter_fn)(uint8_t opcode);

typedef struct {
    frame_decoder_t  dec[UPLINK_PORTS];
    uplink_filter_fn allow[UPLINK_PORTS];  /* NULL = accept every opcode */
    unsigned         master;       /* port that masks the others; UPLINK_PORTS = none */
    uint32_t         master_hold_ms;
    uint32_t         master_last_ms;  /* last motion command seen on the master port */
    bool             master_seen;
    bool             mask_on;         /* TC_LINK_MASK(1) in force (until it lapses) */
    uint32_t         mask_ms;         /* when it was last received */
    registry_t      *reg;
    int              last_status;  /* rover_status_t of the last command */
    bool             have_status;  /* false until the first command runs */
} uplink_t;

void uplink_init(uplink_t *u, registry_t *reg);

/** Install (or clear, with NULL) the opcode filter of `port`. */
void uplink_set_filter(uplink_t *u, unsigned port, uplink_filter_fn allow);

/**
 * Make `port` the master of motion: while it keeps sending TC_ARM / TC_SET_THROTTLE
 * (one within the last `hold_ms`), the same commands arriving on any other port are
 * dropped without a trace (no dispatch, LAST_CMD_STATUS untouched). Two drivers on two
 * links would otherwise overwrite each other's throttle (rover moves in jerks).
 * A disarm is never masked: stopping is allowed from anywhere. Once the master goes
 * quiet for `hold_ms` the other ports drive again. `port` >= UPLINK_PORTS clears it.
 *
 * The master can also mask the others outright with TC_LINK_MASK(1) (the other link is
 * a sensor, not a driver), repeated at least every UPLINK_MASK_HOLD_MS; TC_LINK_MASK
 * from any other port is rejected as an unknown command.
 */
void uplink_set_master(uplink_t *u, unsigned port, uint32_t hold_ms);

/** Feed one byte received on `port`; may complete a frame and dispatch it.
 *  Bytes for a port >= UPLINK_PORTS are ignored. */
void uplink_feed_port(uplink_t *u, unsigned port, uint8_t b, uint32_t now_ms);

/** Feed a single byte received on the primary link (port 0). */
void uplink_feed(uplink_t *u, uint8_t b, uint32_t now_ms);

/** Drain everything currently available on the link (port 0). */
void uplink_pump(uplink_t *u, const link_t *link, uint32_t now_ms);

#endif /* ROVER_CORE_UPLINK_H */
