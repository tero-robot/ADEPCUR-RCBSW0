#include "app/link_uart.h"

static void link_uart_write(void *ctx, const uint8_t *data, size_t len)
{
    StreamBufferHandle_t tx = (StreamBufferHandle_t)ctx;
    xStreamBufferSend(tx, data, len, portMAX_DELAY);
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
