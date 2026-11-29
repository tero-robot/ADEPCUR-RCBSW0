#ifndef DRIVERS_UART3_H
#define DRIVERS_UART3_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "stream_buffer.h"

/**
 * USART3: segundo link de tierra de la Blue Pill (PB10 TX3 / PB11 RX3,
 * 115200 8N1, 3,3 V), cableado a la ESP32-S3 ("oído"): S3 GPIO17 TX -> PB11,
 * S3 GPIO18 RX <- PB10. Sólo existe con LINK_AUX_USART3 (board/config.h).
 *
 * Mismo esquema que hover_uart (sin tarea propia):
 *   RX: la ISR empuja cada byte a `rx_stream` (lo drena la tarea control).
 *   TX: uart3_write() encola en `tx_stream` y prende TXEIE; la ISR lo vacía.
 * Un solo escritor por stream: la ISR escribe RX, la tarea control escribe TX.
 */
void uart3_init(StreamBufferHandle_t rx_stream, StreamBufferHandle_t tx_stream);

/** Encola `len` bytes enteros o nada (false si no entran). No bloquea. */
bool uart3_write(const uint8_t *data, size_t len);

#endif /* DRIVERS_UART3_H */
