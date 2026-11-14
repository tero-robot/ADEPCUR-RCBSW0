#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/**
 * FreeRTOS configuration for STM32F411 (Cortex-M4F) at 96 MHz.
 * See https://www.freertos.org/a00110.html for the full option reference.
 */

#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 1
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#if defined(BOARD_BLUEPILL)
/* STM32F103C8 (Cortex-M3): 72 MHz with the crystal, 64 MHz without it, so the
 * tick is derived from the clock actually configured by board_clock_init().
 * Only 20 KB of RAM: the heap holds every task stack and stream buffer (~8 KB
 * in use today). */
#ifndef __ASSEMBLER__
#include <stdint.h>
extern uint32_t SystemCoreClock;
#endif
#define configCPU_CLOCK_HZ                      (SystemCoreClock)
#define configTOTAL_HEAP_SIZE                   (12 * 1024)
#else
#define configCPU_CLOCK_HZ                      (96000000UL)
#define configTOTAL_HEAP_SIZE                   (32 * 1024)
#endif
#define configTICK_RATE_HZ                      (1000)
#define configMAX_PRIORITIES                    (5)
#define configMINIMAL_STACK_SIZE                (128)
#define configMAX_TASK_NAME_LEN                 (12)
#define configUSE_16_BIT_TICKS                  0
#define configIDLE_SHOULD_YIELD                 1
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configUSE_STREAM_BUFFERS                1
#define configQUEUE_REGISTRY_SIZE               8
#define configCHECK_FOR_STACK_OVERFLOW          2
#define configUSE_MALLOC_FAILED_HOOK            1
#define configSUPPORT_STATIC_ALLOCATION         0
#define configSUPPORT_DYNAMIC_ALLOCATION        1

/* Hooks / runtime stats */
#define configGENERATE_RUN_TIME_STATS           0
#define configUSE_TRACE_FACILITY                0

/* Software timers */
#define configUSE_TIMERS                        1
#define configTIMER_TASK_PRIORITY               (configMAX_PRIORITIES - 1)
#define configTIMER_QUEUE_LENGTH                8
#define configTIMER_TASK_STACK_DEPTH            (configMINIMAL_STACK_SIZE * 2)

/* Optional API */
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1

/* ---- Cortex-M interrupt priority configuration ------------------------ *
 * STM32F4 implements 4 priority bits. Keep the two library priority macros
 * consistent with that. Interrupts that call FreeRTOS "FromISR" APIs must be
 * at or below (numerically >=) configMAX_SYSCALL_INTERRUPT_PRIORITY.          */
#define configPRIO_BITS                         4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY      15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5

#define configKERNEL_INTERRUPT_PRIORITY \
    (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
    (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

/* Map the CMSIS exception handler names onto the FreeRTOS port handlers, so
 * the standard STM32 vector table (from the CMSIS startup file) just works. */
#define vPortSVCHandler     SVC_Handler
#define xPortPendSVHandler  PendSV_Handler
#define xPortSysTickHandler SysTick_Handler

/* assert() for FreeRTOS; halt so a debugger can inspect the call site. */
#define configASSERT(x)                                       \
    do {                                                      \
        if ((x) == 0) {                                       \
            taskDISABLE_INTERRUPTS();                         \
            for (;;) {                                        \
            }                                                 \
        }                                                     \
    } while (0)

#endif /* FREERTOS_CONFIG_H */
