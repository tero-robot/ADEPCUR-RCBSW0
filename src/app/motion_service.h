#ifndef APP_MOTION_SERVICE_H
#define APP_MOTION_SERVICE_H

#include "rover_core/service.h"

/**
 * Motion service: the target-side adapter around the host-tested
 * motion_control core. It drives the L298N from the control loop.
 *   Commands:   TC_ARM, TC_SET_THROTTLE.
 *   Telemetry:  ARM, failsafe, throttle L/R (see TM_STATE in protocol.h).
 */
service_t *motion_service(void);

#endif /* APP_MOTION_SERVICE_H */
