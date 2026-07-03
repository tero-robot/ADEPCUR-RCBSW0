#include "drivers/usb_cdc.h"

#ifdef USE_USB_CDC

#include "stm32f4xx.h"
#include "tusb.h"

static StreamBufferHandle_t s_rx_stream;
static StreamBufferHandle_t s_tx_stream;

void usb_cdc_set_streams(StreamBufferHandle_t rx_stream, StreamBufferHandle_t tx_stream)
{
    s_rx_stream = rx_stream;
    s_tx_stream = tx_stream;
}

/*
 * Board glue that TinyUSB's dwc2_stm32 layer does NOT do itself: enable the
 * OTG-FS peripheral clock, route PA11 (DM) / PA12 (DP) to AF10, and set the
 * interrupt priority into the FreeRTOS syscall-safe range (TinyUSB enables the
 * IRQ itself). The 48 MHz USB clock is already provided by the PLL (PLLQ = 4).
 */
static void usb_hw_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;

    GPIOA->MODER = (GPIOA->MODER & ~((3u << (11 * 2)) | (3u << (12 * 2)))) |
                   (2u << (11 * 2)) | (2u << (12 * 2));            /* AF mode   */
    GPIOA->OSPEEDR |= (3u << (11 * 2)) | (3u << (12 * 2));         /* high speed */
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~((0xFu << ((11 - 8) * 4)) | (0xFu << ((12 - 8) * 4)))) |
                    (10u << ((11 - 8) * 4)) | (10u << ((12 - 8) * 4)); /* AF10   */

    RCC->AHB2ENR |= RCC_AHB2ENR_OTGFSEN;                          /* OTG-FS clk */

    /* Must be >= configMAX_SYSCALL_INTERRUPT_PRIORITY so the ISR may use the
     * FreeRTOS "FromISR" APIs that TinyUSB's FreeRTOS OSAL calls. */
    NVIC_SetPriority(OTG_FS_IRQn, 6);
}

void usb_cdc_task(void *arg)
{
    (void)arg;

    usb_hw_init();
    tud_init(0);  /* rhport 0 = OTG-FS */

    uint8_t buf[64];
    for (;;) {
        /* Service USB events; wake at least every 10 ms (argument is in
         * milliseconds) so pending TX is sent even when the host is quiet. */
        tud_task_ext(10, false);

        if (!tud_cdc_connected()) {
            continue;
        }

        /* TX: telemetry frames queued by the control task -> CDC. */
        size_t n = xStreamBufferReceive(s_tx_stream, buf, sizeof buf, 0);
        if (n > 0) {
            tud_cdc_write(buf, (uint32_t)n);
            tud_cdc_write_flush();
        }

        /* RX: received command bytes -> the same stream the control task drains. */
        uint32_t avail = tud_cdc_available();
        if (avail > 0) {
            uint32_t m = tud_cdc_read(buf, sizeof buf);
            xStreamBufferSend(s_rx_stream, buf, m, 0);
        }
    }
}

/* OTG-FS interrupt -> TinyUSB. Overrides the weak handler in the CMSIS startup. */
void OTG_FS_IRQHandler(void)
{
    tud_int_handler(0);
}

#endif /* USE_USB_CDC */
