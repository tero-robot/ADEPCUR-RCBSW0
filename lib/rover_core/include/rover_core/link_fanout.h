#ifndef ROVER_CORE_LINK_FANOUT_H
#define ROVER_CORE_LINK_FANOUT_H

#include <stdbool.h>
#include <stddef.h>

#include "rover_core/link.h"

/**
 * Fan-out link: one link_t whose writes are copied to several links, so the
 * downlink publishes the same TM_STATE frame on every ground link (USART1 to
 * the ESP32-CAM and USART3 to the ESP32-S3 on the Blue Pill). Each member link
 * decides on its own whether the frame fits (whole-frame-or-drop), so a stalled
 * link never blocks or corrupts the others. Reads are not supported (-1): the
 * receive side goes per port into the uplink (uplink_feed_port).
 */
#define LINK_FANOUT_MAX 2

typedef struct {
    const link_t *links[LINK_FANOUT_MAX];
    size_t        count;
} link_fanout_t;

void link_fanout_init(link_fanout_t *f);

/** Add a member link (must outlive the fan-out). False if full or NULL. */
bool link_fanout_add(link_fanout_t *f, const link_t *member);

/** A link_t that writes to every member of `f` (which must outlive it). */
link_t link_fanout_make(link_fanout_t *f);

#endif /* ROVER_CORE_LINK_FANOUT_H */
