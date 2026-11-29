#include "FreeRTOS.h"
#include "task.h"

#include "app/tasks.h"
#include "board/board.h"
#include "board/mcu.h"
#include "drivers/led.h"
#ifndef USE_HOVERBOARD
#include "drivers/motor.h"
#endif

#ifdef USE_BOOTLOADER
extern const uint32_t g_pfnVectors[];   /* startup_stm32f411xe.s */
#endif

int main(void)
{
#ifdef USE_BOOTLOADER
    /* Behind ADEPCUR-BOOT our vector table is at 0x08004200, not 0x08000000.
     * The bootloader already sets VTOR before jumping; set it again here so the
     * app is also correct when started straight from a debugger. FreeRTOS reads
     * the initial MSP through VTOR when it starts the scheduler. */
    SCB->VTOR = (uint32_t)g_pfnVectors;
    __DSB();
#endif
    board_clock_init();   /* SYSCLK -> 96 MHz Blackpill / 72 MHz Blue Pill (must be first) */
    led_init();
#ifndef USE_HOVERBOARD
    motor_init();         /* motors start coasting */
#endif

    app_run();            /* creates tasks + starts the scheduler; never returns */

    for (;;) {
    }
}

/* ---- FreeRTOS hooks --------------------------------------------------- */

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    /* A task overflowed its stack: stop so it is caught in a debugger. */
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}
