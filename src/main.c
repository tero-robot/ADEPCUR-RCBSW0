#include "FreeRTOS.h"
#include "task.h"

#include "app/tasks.h"
#include "board/board.h"
#include "drivers/led.h"
#include "drivers/motor.h"

int main(void)
{
    board_clock_init();   /* SYSCLK -> 96 MHz (must be first) */
    led_init();
    motor_init();         /* motors start coasting */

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
