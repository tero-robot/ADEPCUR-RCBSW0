#ifndef DRIVERS_USB_CDC_H
#define DRIVERS_USB_CDC_H

#include "FreeRTOS.h"
#include "stream_buffer.h"

/**
 * Native USB-CDC comms backend (TinyUSB, OTG-FS). Alternative to the USART1
 * link, selected at build time with -DUSE_USB_CDC=ON. Presents a virtual serial
 * port (/dev/ttyACM*) over the same USB cable used for flashing, so the board
 * needs no soldered UART header.
 *
 * Ownership mirrors the UART backend: a single task owns all USB interaction
 * and bridges it to the same RX/TX stream buffers the control task uses, so
 * nothing above the link layer changes.
 */

/* Remember the stream buffers the USB task bridges (call before creating it). */
void usb_cdc_set_streams(StreamBufferHandle_t rx_stream, StreamBufferHandle_t tx_stream);

/* FreeRTOS task body: brings up OTG-FS + TinyUSB, then pumps CDC <-> streams. */
void usb_cdc_task(void *arg);

#endif /* DRIVERS_USB_CDC_H */
