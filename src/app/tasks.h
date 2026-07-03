#ifndef APP_TASKS_H
#define APP_TASKS_H

/**
 * Build the RTOS objects, wire up the services and start the scheduler.
 * Does not return.
 *
 * Tasks:
 *   control  - drains RX bytes -> uplink (decode + dispatch), runs the service
 *              control loops, and publishes TM_STATE once per second. Sole
 *              owner of all service state (no locks needed).
 *   tx       - drains the TX stream buffer and writes it out of USART1. Sole
 *              owner of the transmit path.
 * The USART1 ISR is the sole owner of the receive path (ISR -> RX stream).
 */
void app_run(void);

#endif /* APP_TASKS_H */
