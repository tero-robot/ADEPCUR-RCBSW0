#ifndef APP_LINK_UART_H
#define APP_LINK_UART_H

#include "FreeRTOS.h"
#include "rover_core/link.h"
#include "stream_buffer.h"

/**
 * Build a core link_t whose writes are queued into `tx_stream`. The transport
 * is backend-agnostic: the same link is reused for the USART1 TX task and the
 * USB-CDC task, which drain `tx_stream` and push the bytes out. Reads are
 * unused on the target -- received bytes are fed into the uplink directly.
 */
link_t link_uart_make(StreamBufferHandle_t tx_stream);

/**
 * Link de la USART3 (segundo link de tierra, Blue Pill, LINK_AUX_USART3):
 * escribe frame entero o nada en el stream de TX de drivers/uart3, que vacía
 * su ISR. Sólo definido si LINK_AUX_USART3.
 */
link_t link_uart3_make(void);

#endif /* APP_LINK_UART_H */
