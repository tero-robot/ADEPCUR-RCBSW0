#ifndef ROVER_CORE_SERVICE_H
#define ROVER_CORE_SERVICE_H

#include <stdint.h>

#include "rover_core/command.h"
#include "rover_core/telemetry.h"

/**
 * Service interface.
 *
 * A "service" is the unit of extensibility for the rover firmware. Each service
 * owns a slice of behaviour and implements up to four optional hooks:
 *
 *   init()       - one-time setup.
 *   tick()       - the periodic control loop, called with the current time.
 *   on_command() - react to an uplink command (return a rover_status_t, or
 *                  ROVER_NOT_HANDLED if the verb is not ours).
 *   publish()    - contribute this service's fields to the downlink telemetry.
 *
 * Future services (wheel odometry + PID, IMU + Madgwick, battery monitor, ...)
 * just implement this interface and register themselves; nothing else changes.
 *
 * Any hook may be NULL if the service does not need it.
 */
typedef struct service_s service_t;

typedef struct {
    void (*init)(service_t *self);
    void (*tick)(service_t *self, uint32_t now_ms);
    int  (*on_command)(service_t *self, const command_t *cmd, uint32_t now_ms);
    void (*publish)(service_t *self, tlm_writer_t *w);
} service_vtable_t;

struct service_s {
    const char             *name;  /* for logging/debugging */
    const service_vtable_t *vt;
    void                   *state; /* service-private data */
};

#endif /* ROVER_CORE_SERVICE_H */
