#ifndef DRIVERS_UART_H
#define DRIVERS_UART_H

#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "stream_buffer.h"

/**
 * USART1 driver (PA9 TX / PA10 RX, 115200 8N1).
 *
 * Received bytes are pushed from the ISR into `rx_stream`, decoupling the
 * interrupt from frame parsing. Transmission is a simple polled write, called
 * only from the dedicated TX task so the USART data register has a single
 * owner.
 */
void uart_init(StreamBufferHandle_t rx_stream);
void uart_write(const uint8_t *data, size_t len);

#endif /* DRIVERS_UART_H */
