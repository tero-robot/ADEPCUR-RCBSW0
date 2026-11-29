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

/**
 * Optional per-port opcode filter: return true to accept `opcode` on that
 * port. A rejected command is not dispatched and reports ROVER_ERR_UNKNOWN_CMD
 * (e.g. maintenance commands that only make sense on the primary link).
 */
typedef bool (*uplink_filter_fn)(uint8_t opcode);

typedef struct {
    frame_decoder_t  dec[UPLINK_PORTS];
    uplink_filter_fn allow[UPLINK_PORTS];  /* NULL = accept every opcode */
    registry_t      *reg;
    int              last_status;  /* rover_status_t of the last command */
    bool             have_status;  /* false until the first command runs */
} uplink_t;

void uplink_init(uplink_t *u, registry_t *reg);

/** Install (or clear, with NULL) the opcode filter of `port`. */
void uplink_set_filter(uplink_t *u, unsigned port, uplink_filter_fn allow);

/** Feed one byte received on `port`; may complete a frame and dispatch it.
 *  Bytes for a port >= UPLINK_PORTS are ignored. */
void uplink_feed_port(uplink_t *u, unsigned port, uint8_t b, uint32_t now_ms);

/** Feed a single byte received on the primary link (port 0). */
void uplink_feed(uplink_t *u, uint8_t b, uint32_t now_ms);

/** Drain everything currently available on the link (port 0). */
void uplink_pump(uplink_t *u, const link_t *link, uint32_t now_ms);

#endif /* ROVER_CORE_UPLINK_H */
