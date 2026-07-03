#ifndef DRIVERS_LED_H
#define DRIVERS_LED_H

#include <stdbool.h>

/* Onboard LED on PC13 (active-low). */
void led_init(void);
void led_set(bool on);
void led_toggle(void);

/**
 * LED mode, applied by the heartbeat task (the LED's single owner).
 *   HEARTBEAT (default) - blink: proves the board booted and the scheduler runs.
 *   ON / OFF            - forced solid, e.g. from the TC_LED command.
 */
typedef enum {
    LED_MODE_HEARTBEAT = 0,
    LED_MODE_ON = 1,
    LED_MODE_OFF = 2,
} led_mode_t;

/* Request a mode (safe to call from any task; just stores the mode). */
void led_set_mode(led_mode_t mode);

/* Apply the current mode once. MUST be called from a single task only. */
void led_service_tick(void);

#endif /* DRIVERS_LED_H */
