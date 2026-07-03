#ifndef ROVER_CORE_MOTION_CONTROL_H
#define ROVER_CORE_MOTION_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

#include "rover_core/command.h"
#include "rover_core/telemetry.h"

/**
 * Hardware-independent motion logic for the two motor pairs.
 *
 * This is the brain of the "motion" service, kept free of any HAL/motor-driver
 * dependency so it can be unit tested on the host. The target-side
 * motion_service is a thin adapter that pushes motion_control_output_l/r() into
 * the L298N driver each tick.
 *
 * Handled commands:
 *   ARM                       -> allow actuation
 *   DISARM                    -> stop and forbid actuation
 *   SET_THROTTLE <l> <r>      -> per-side power in [-1.0, 1.0]
 *
 * Safety:
 *   - Throttle is only applied while armed; the outputs read 0 when disarmed.
 *   - A comms-loss failsafe zeroes the throttle if no SET_THROTTLE arrives
 *     within `failsafe_ms` (set to 0 to disable).
 */
typedef struct {
    bool     armed;
    float    throttle_l;    /* last commanded, clamped to [-1, 1] */
    float    throttle_r;
    uint32_t last_cmd_ms;   /* time of the last SET_THROTTLE */
    uint32_t failsafe_ms;   /* 0 disables the comms-loss failsafe */
    bool     failsafe_active;
} motion_control_t;

void motion_control_init(motion_control_t *m, uint32_t failsafe_ms);

/** Returns a rover_status_t, or ROVER_NOT_HANDLED if the verb is not ours. */
int motion_control_on_command(motion_control_t *m, const command_t *cmd, uint32_t now_ms);

/** Periodic control loop: enforces the comms-loss failsafe. */
void motion_control_tick(motion_control_t *m, uint32_t now_ms);

/** Append ARM / THR_L / THR_R (and FS on failsafe) telemetry fields. */
void motion_control_publish(motion_control_t *m, tlm_writer_t *w);

/** Effective outputs to drive the motors with (0 unless armed). */
float motion_control_output_l(const motion_control_t *m);
float motion_control_output_r(const motion_control_t *m);

#endif /* ROVER_CORE_MOTION_CONTROL_H */
