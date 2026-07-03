#ifndef APP_SYS_SERVICE_H
#define APP_SYS_SERVICE_H

#include "rover_core/service.h"

/**
 * System/housekeeping service.
 *   Commands:   TC_LED (diagnostic LED on/off).
 *   Telemetry:  LED state byte (see the TM_STATE layout in protocol.h).
 * OBT and last-command status are handled by the downlink itself.
 */
service_t *sys_service(void);

#endif /* APP_SYS_SERVICE_H */
