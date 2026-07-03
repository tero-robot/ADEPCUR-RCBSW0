#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

/**
 * TinyUSB configuration for the native USB-CDC comms backend.
 *
 * Only compiled when the firmware is built with -DUSE_USB_CDC=ON. The board is
 * an STM32F411 using the OTG-FS controller (Synopsys dwc2), full speed, device
 * only, presenting a single CDC ACM virtual serial port (/dev/ttyACM*).
 */

#define CFG_TUSB_MCU            OPT_MCU_STM32F4
#define CFG_TUSB_OS             OPT_OS_FREERTOS
#define CFG_TUSB_RHPORT0_MODE   (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

#define CFG_TUSB_DEBUG          0

#ifndef CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_SECTION
#endif
#ifndef CFG_TUSB_MEM_ALIGN
#define CFG_TUSB_MEM_ALIGN      __attribute__((aligned(4)))
#endif

/* ---- Device stack ---- */
#define CFG_TUD_ENABLED         1
#define CFG_TUD_ENDPOINT0_SIZE  64

/* Enabled classes: CDC only. */
#define CFG_TUD_CDC             1
#define CFG_TUD_MSC             0
#define CFG_TUD_HID             0
#define CFG_TUD_MIDI            0
#define CFG_TUD_VENDOR          0

/* CDC FIFO sizes (comfortably above our ~15-byte telemetry frames). */
#define CFG_TUD_CDC_RX_BUFSIZE  256
#define CFG_TUD_CDC_TX_BUFSIZE  256
#define CFG_TUD_CDC_EP_BUFSIZE  64

#endif /* TUSB_CONFIG_H */
