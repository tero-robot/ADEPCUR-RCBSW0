#ifndef DRIVERS_MOTOR_H
#define DRIVERS_MOTOR_H

/**
 * L298N dual H-bridge driver for the two motor pairs.
 *
 * Each side has one PWM "enable" input (speed) and two direction inputs. The
 * throttle argument is a normalised float in [-1.0, 1.0]:
 *   > 0 forward, < 0 reverse, 0 (or |t| rounding to 0 duty) coasts.
 * Values are clamped to the valid range.
 */
void motor_init(void);
void motor_set_left(float throttle);
void motor_set_right(float throttle);
void motor_coast(void);   /* stop both pairs immediately */

#endif /* DRIVERS_MOTOR_H */
