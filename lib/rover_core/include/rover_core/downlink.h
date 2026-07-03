#ifndef ROVER_CORE_DOWNLINK_H
#define ROVER_CORE_DOWNLINK_H

#include <stddef.h>
#include <stdint.h>

#include "rover_core/frame.h"
#include "rover_core/link.h"
#include "rover_core/registry.h"
#include "rover_core/uplink.h"

/**
 * Downlink pipeline: build one TM_STATE frame and send it over the link.
 *
 * The payload starts with the housekeeping fields the spec asks for -- OBT
 * (seconds since boot) and the last command status -- followed by the fields
 * each service contributes via its publish() hook, in registration order.
 * See the TM_STATE layout in protocol.h.
 */
typedef struct {
    registry_t   *reg;
    uplink_t     *up;
    const link_t *link;
    uint8_t       payload[FRAME_PAYLOAD_BUF];
    uint8_t       frame[FRAME_MAX_SIZE];
} downlink_t;

void downlink_init(downlink_t *d, registry_t *reg, uplink_t *up, const link_t *link);

/** Assemble and transmit one TM_STATE frame. OBT = now_ms / 1000. */
void downlink_publish(downlink_t *d, uint32_t now_ms);

#endif /* ROVER_CORE_DOWNLINK_H */
