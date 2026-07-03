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
 */
typedef struct {
    frame_decoder_t dec;
    registry_t     *reg;
    int             last_status;  /* rover_status_t of the last command */
    bool            have_status;  /* false until the first command runs */
} uplink_t;

void uplink_init(uplink_t *u, registry_t *reg);

/** Feed a single received byte; may complete a frame and dispatch a command. */
void uplink_feed(uplink_t *u, uint8_t b, uint32_t now_ms);

/** Drain everything currently available on the link. */
void uplink_pump(uplink_t *u, const link_t *link, uint32_t now_ms);

#endif /* ROVER_CORE_UPLINK_H */
