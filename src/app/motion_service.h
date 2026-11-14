#ifndef APP_MOTION_SERVICE_H
#define APP_MOTION_SERVICE_H

#include "rover_core/motion_control.h"
#include "rover_core/service.h"

/**
 * Motion service: the target-side adapter around the host-tested
 * motion_control core.
 *   Commands:   TC_ARM, TC_SET_THROTTLE.
 *   Telemetry:  ARM, failsafe, throttle L/R (see TM_STATE in protocol.h).
 *
 * Actuation depends on the build:
 *   USE_HOVERBOARD  - this service only computes the gated outputs; the
 *                     hover_service (registered after it) reads them via
 *                     motion_service_state() and sends them to the ESC.
 *   otherwise       - drives the L298N directly from tick().
 */
service_t *motion_service(void);

/** Read-only view of the motion state, for the actuator service. Only call
 * from the control task (which owns all service state). */
const motion_control_t *motion_service_state(void);

/** Force disarm (outputs to 0). Control task only. */
void motion_service_disarm(void);

#endif /* APP_MOTION_SERVICE_H */
