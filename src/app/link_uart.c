#include "app/link_uart.h"

#include "board/config.h"
#include "drivers/uart3.h"

static void link_uart_write(void *ctx, const uint8_t *data, size_t len)
{
    StreamBufferHandle_t tx = (StreamBufferHandle_t)ctx;
    /* Whole-frame-or-drop, never blocking. If the consumer (UART TX task or USB
     * task) is absent or slow and the buffer can't hold the whole frame, drop
     * it rather than block the control loop (which also runs the motor
     * failsafe) or write a partial/corrupt frame. Telemetry is periodic, so a
     * dropped frame is harmless. */
    if (xStreamBufferSpacesAvailable(tx) >= len) {
        xStreamBufferSend(tx, data, len, 0);
    }
}

static int link_uart_read(void *ctx)
{
    (void)ctx;
    return -1; /* target RX is fed straight into the uplink, not via the link */
}

link_t link_uart_make(StreamBufferHandle_t tx_stream)
{
    link_t l = {
        .ctx = tx_stream,
        .write = link_uart_write,
        .read_byte = link_uart_read,
    };
    return l;
}

#if LINK_AUX_USART3
static void link_uart3_write(void *ctx, const uint8_t *data, size_t len)
{
    (void)ctx;
    /* Frame entero o nada, sin bloquear (mismo criterio que arriba). */
    (void)uart3_write(data, len);
}

link_t link_uart3_make(void)
{
    link_t l = {
        .ctx = NULL,
        .write = link_uart3_write,
        .read_byte = link_uart_read,
    };
    return l;
}
#endif
