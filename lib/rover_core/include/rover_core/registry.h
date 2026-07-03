#ifndef ROVER_CORE_REGISTRY_H
#define ROVER_CORE_REGISTRY_H

#include <stddef.h>
#include <stdint.h>

#include "rover_core/service.h"

/**
 * Static registry of services.
 *
 * The application builds an array of service_t* at startup and hands it to the
 * registry. The registry then fans init / tick / command dispatch / publish out
 * across all of them, in registration order.
 */
typedef struct {
    service_t **items;
    size_t      count;
} registry_t;

void registry_init(registry_t *r, service_t **items, size_t count);

/** Call init() on every service. */
void registry_init_all(registry_t *r);

/** Call tick() on every service that has one. */
void registry_tick_all(registry_t *r, uint32_t now_ms);

/**
 * Offer `cmd` to each service in turn. The first service whose on_command()
 * returns something other than ROVER_NOT_HANDLED wins, and its status is
 * returned. If no service claims the command, ROVER_ERR_UNKNOWN_CMD.
 */
int registry_dispatch(registry_t *r, const command_t *cmd, uint32_t now_ms);

/** Ask every service to append its telemetry fields to `w`. */
void registry_publish_all(registry_t *r, tlm_writer_t *w);

#endif /* ROVER_CORE_REGISTRY_H */
