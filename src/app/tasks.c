#include "app/tasks.h"

#include "FreeRTOS.h"
#include "stream_buffer.h"
#include "task.h"

#include "app/hover_service.h"
#include "app/link_uart.h"
#include "app/motion_service.h"
#include "app/sys_service.h"
#include "board/config.h"
#include "drivers/led.h"
#include "drivers/uart.h"
#include "drivers/usb_cdc.h"
#include "rover_core/downlink.h"
#include "rover_core/registry.h"
#include "rover_core/uplink.h"

#define RX_STREAM_BYTES 256
#define TX_STREAM_BYTES 256

#define CONTROL_TASK_STACK   512  /* words */
#define TX_TASK_STACK        256
#define HEARTBEAT_TASK_STACK 128
#define USB_TASK_STACK       512
#define CONTROL_TASK_PRIO    3
#define TX_TASK_PRIO         2
#define HEARTBEAT_TASK_PRIO  1    /* lowest: liveness must not starve real work */
#define USB_TASK_PRIO        3

#define HEARTBEAT_PERIOD_MS  250  /* toggle every 250 ms -> ~2 Hz blink */

static StreamBufferHandle_t s_rx_stream;
static StreamBufferHandle_t s_tx_stream;

static registry_t s_registry;
static uplink_t   s_uplink;
static downlink_t s_downlink;
static link_t     s_link;
#ifdef USE_HOVERBOARD
#define SERVICE_COUNT 3
#else
#define SERVICE_COUNT 2
#endif
static service_t *s_services[SERVICE_COUNT];

static uint32_t now_ms(void)
{
    return (uint32_t)xTaskGetTickCount() * (uint32_t)portTICK_PERIOD_MS;
}

/* Owns all service state: RX decode/dispatch, control loops, telemetry. */
static void control_task(void *arg)
{
    (void)arg;
    const TickType_t block = pdMS_TO_TICKS(CONTROL_TICK_MS);
    uint32_t last_tlm = 0;
    uint8_t buf[64];

    for (;;) {
#ifdef USE_HOVERBOARD
        /* TC_HOVER_BRIDGE: raw byte bridge to the hoverboard (firmware update
         * from the ESP32). No services, no telemetry: nothing else may write to
         * the ground TX while bridged bytes go through it. */
        if (hover_service_bridge_active()) {
            hover_service_bridge_pump(s_rx_stream, s_tx_stream);
            continue;
        }
#endif
        size_t n = xStreamBufferReceive(s_rx_stream, buf, sizeof buf, block);
        uint32_t now = now_ms();

        for (size_t i = 0; i < n; i++) {
            uplink_feed(&s_uplink, buf[i], now);
#ifdef USE_HOVERBOARD
            if (hover_service_bridge_active()) {
                break;   /* bytes after TC_HOVER_BRIDGE are dropped; the ESP32 waits */
            }
#endif
        }
#ifdef USE_HOVERBOARD
        if (hover_service_bridge_active()) {
            continue;
        }
#endif

        registry_tick_all(&s_registry, now);

        if ((now - last_tlm) >= TELEMETRY_PERIOD_MS) {
            downlink_publish(&s_downlink, now);
            last_tlm = now;
        }
    }
}

/* Liveness indicator: blink PC13 (unless TC_LED forced it solid). If this LED
 * is blinking, the clock came up and the scheduler is running. */
static void heartbeat_task(void *arg)
{
    (void)arg;
    const TickType_t period = pdMS_TO_TICKS(HEARTBEAT_PERIOD_MS);
    for (;;) {
        led_service_tick();
        vTaskDelay(period);
    }
}

#ifndef USE_USB_CDC
/* Owns the transmit path: drain the TX stream buffer into USART1. */
static void tx_task(void *arg)
{
    (void)arg;
    uint8_t buf[64];
    for (;;) {
        size_t n = xStreamBufferReceive(s_tx_stream, buf, sizeof buf, portMAX_DELAY);
        if (n > 0) {
            uart_write(buf, n);
        }
    }
}
#endif /* !USE_USB_CDC */

void app_run(void)
{
    s_rx_stream = xStreamBufferCreate(RX_STREAM_BYTES, 1);
    s_tx_stream = xStreamBufferCreate(TX_STREAM_BYTES, 1);
    configASSERT(s_rx_stream != NULL);
    configASSERT(s_tx_stream != NULL);

#ifndef USE_USB_CDC
    uart_init(s_rx_stream);
#endif

    s_services[0] = sys_service();     /* registration order defines the */
    s_services[1] = motion_service();  /* TM_STATE field order            */
#ifdef USE_HOVERBOARD
    s_services[2] = hover_service();   /* after motion: sends its outputs */
#endif
    registry_init(&s_registry, s_services, SERVICE_COUNT);
    registry_init_all(&s_registry);

    uplink_init(&s_uplink, &s_registry);
    s_link = link_uart_make(s_tx_stream);
    downlink_init(&s_downlink, &s_registry, &s_uplink, &s_link);

    xTaskCreate(control_task, "control", CONTROL_TASK_STACK, NULL, CONTROL_TASK_PRIO, NULL);
    xTaskCreate(heartbeat_task, "hb", HEARTBEAT_TASK_STACK, NULL, HEARTBEAT_TASK_PRIO, NULL);
#ifdef USE_USB_CDC
    usb_cdc_set_streams(s_rx_stream, s_tx_stream);
    xTaskCreate(usb_cdc_task, "usb", USB_TASK_STACK, NULL, USB_TASK_PRIO, NULL);
#else
    xTaskCreate(tx_task, "tx", TX_TASK_STACK, NULL, TX_TASK_PRIO, NULL);
#endif

    vTaskStartScheduler();

    for (;;) {
        /* only reached if the scheduler could not be started */
    }
}
