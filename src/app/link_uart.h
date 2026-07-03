#ifndef APP_LINK_UART_H
#define APP_LINK_UART_H

#include "FreeRTOS.h"
#include "rover_core/link.h"
#include "stream_buffer.h"

/**
 * Build a core link_t whose writes are queued into `tx_stream` (drained by the
 * TX task and pushed out of USART1). Reads are unused on the target: received
 * bytes are fed into the uplink directly from the control task.
 */
link_t link_uart_make(StreamBufferHandle_t tx_stream);

#endif /* APP_LINK_UART_H */
