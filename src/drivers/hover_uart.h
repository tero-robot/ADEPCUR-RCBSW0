#ifndef DRIVERS_HOVER_UART_H
#define DRIVERS_HOVER_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "stream_buffer.h"

/**
 * USART2 driver for the hoverboard link (PA2 TX / PA3 RX, HOVER_UART_BAUD 8N1).
 *
 * Fully interrupt driven, no task of its own:
 *   RX: the ISR pushes every byte into `rx_stream`.
 *   TX: hover_uart_write() queues a whole frame into `tx_stream` and enables
 *       TXE; the ISR drains it one byte per interrupt.
 *
 * Single-writer / single-reader on each stream buffer, as FreeRTOS requires:
 * the control task is the only writer of `tx_stream` and only reader of
 * `rx_stream`; the ISR is the other end of both.
 */
void hover_uart_init(StreamBufferHandle_t rx_stream, StreamBufferHandle_t tx_stream);

/**
 * Queue a complete frame for transmission. Whole-frame-or-drop, never blocks:
 * returns false (and sends nothing) if the TX buffer can't hold all of it.
 * The drive command is re-sent every control tick, so a dropped frame is
 * superseded 20 ms later.
 */
bool hover_uart_write(const uint8_t *data, size_t len);

#endif /* DRIVERS_HOVER_UART_H */
