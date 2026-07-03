#ifndef ROVER_CORE_STATUS_H
#define ROVER_CORE_STATUS_H

/**
 * Command execution status codes.
 *
 * These are reported back in telemetry as LAST_CMD_STATUS (the "CMD" field):
 *   - ROVER_OK        -> "CMD=OK"
 *   - any error code  -> "CMD=ERR:<n>"
 *
 * Keep the numeric values stable: the ground station / ESP32 bridge may map
 * them to human readable strings.
 */
typedef enum {
    ROVER_OK              = 0, /* command executed successfully                */
    ROVER_ERR_UNKNOWN_CMD = 1, /* verb not recognised by any service          */
    ROVER_ERR_ARGS        = 2, /* missing or malformed arguments              */
    ROVER_ERR_RANGE       = 3, /* argument outside the accepted range         */
    ROVER_ERR_NOT_ARMED   = 4, /* actuation command while motors are disarmed */
    ROVER_ERR_INTERNAL    = 5  /* unexpected internal error                   */
} rover_status_t;

/**
 * Sentinel returned by a service's on_command() when the command is not one it
 * handles, so the registry can keep looking for another service.
 *
 * It is intentionally a negative value so it never collides with a real
 * rover_status_t code.
 */
#define ROVER_NOT_HANDLED (-1)

#endif /* ROVER_CORE_STATUS_H */
