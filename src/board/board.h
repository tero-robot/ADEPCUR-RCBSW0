#ifndef BOARD_BOARD_H
#define BOARD_BOARD_H

/**
 * Low-level board bring-up: configure the clock tree to run SYSCLK at 96 MHz
 * from the 25 MHz HSE crystal. Must be called first, before any peripheral or
 * the RTOS scheduler starts (FreeRTOS derives its tick from the core clock).
 */
void board_clock_init(void);

/**
 * Reset into the ADEPCUR-BOOT bootloader (USE_BOOTLOADER builds): leaves the
 * request in RTC backup register 0 (survives the reset) and resets. Never
 * returns. Everything (motors included) goes back to reset state.
 */
__attribute__((noreturn)) void board_enter_bootloader(void);

#endif /* BOARD_BOARD_H */
