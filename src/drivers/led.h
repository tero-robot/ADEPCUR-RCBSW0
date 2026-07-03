#ifndef DRIVERS_LED_H
#define DRIVERS_LED_H

#include <stdbool.h>

/* Onboard LED on PC13 (active-low). */
void led_init(void);
void led_set(bool on);
void led_toggle(void);

#endif /* DRIVERS_LED_H */
