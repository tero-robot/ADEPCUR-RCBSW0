#ifndef BOARD_BOARD_H
#define BOARD_BOARD_H

/**
 * Low-level board bring-up: configure the clock tree to run SYSCLK at 96 MHz
 * from the 25 MHz HSE crystal. Must be called first, before any peripheral or
 * the RTOS scheduler starts (FreeRTOS derives its tick from the core clock).
 */
void board_clock_init(void);

#endif /* BOARD_BOARD_H */
