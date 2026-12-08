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
#include "drivers/uart3.h"
#include "drivers/usb_cdc.h"
#include "rover_core/downlink.h"
#include "rover_core/link_fanout.h"
#include "rover_core/protocol.h"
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

/* Puertos del uplink: cada link de tierra con su propio decodificador. */
#define PORT_MAIN 0u   /* USART1 (ESP32-CAM) o USB-CDC */
#define PORT_AUX  1u   /* USART3 (ESP32-S3), sólo LINK_AUX_USART3 */
#define UPLINK_MASTER_HOLD_MS 1000u   /* S3 callada este tiempo: la cámara vuelve a poder manejar */

#if LINK_AUX_USART3
/* Comandos al ~10 Hz (11 B por frame): 128 B sobran entre dos vueltas de la
 * tarea control (<= CONTROL_TICK_MS). TX: un TM_STATE (37 B) por segundo. */
#define AUX_RX_STREAM_BYTES 256   /* en bridge entran WRITE de 138 B */
#define AUX_TX_STREAM_BYTES 128
static StreamBufferHandle_t s_aux_rx_stream;
static StreamBufferHandle_t s_aux_tx_stream;
static link_t        s_aux_link;
static link_fanout_t s_tm_fanout;
static link_t        s_tm_link;     /* TM_STATE -> USART1 + USART3 */

/* La USART3 puede pedir mantenimiento igual que la USART1: el bootloader
 * (ADEPCUR-BOOT ports/bluepill, desde tarea/bluepill-usart3) escucha por las
 * dos, y el bridge al hoverboard usa el link desde el que se pidió. */
#ifdef USE_HOVERBOARD
static bool aux_write(const uint8_t *data, size_t len)
{
    return uart3_write(data, len);
}
#endif
#endif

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

#ifdef USE_HOVERBOARD
static bool main_write(const uint8_t *data, size_t len)
{
    return xStreamBufferSend(s_tx_stream, data, len, pdMS_TO_TICKS(20)) == len;
}

static unsigned s_bridge_port = PORT_MAIN;   /* link que pidió TC_HOVER_BRIDGE */
#endif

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
#if LINK_AUX_USART3
            if (s_bridge_port == PORT_AUX) {
                hover_service_bridge_pump(s_aux_rx_stream, aux_write);
                continue;
            }
#endif
            hover_service_bridge_pump(s_rx_stream, main_write);
            continue;
        }
#endif
        size_t n = xStreamBufferReceive(s_rx_stream, buf, sizeof buf, block);
        uint32_t now = now_ms();

        for (size_t i = 0; i < n; i++) {
            uplink_feed_port(&s_uplink, PORT_MAIN, buf[i], now);
#ifdef USE_HOVERBOARD
            if (hover_service_bridge_active()) {
                s_bridge_port = PORT_MAIN;
                break;   /* bytes after TC_HOVER_BRIDGE are dropped; the ESP32 waits */
            }
#endif
        }
#ifdef USE_HOVERBOARD
        if (hover_service_bridge_active()) {
            continue;
        }
#endif

#if LINK_AUX_USART3
        /* USART3: sin bloquear (la espera es sobre USART1, a lo sumo
         * CONTROL_TICK_MS). Decodificador propio: PORT_AUX. Si la S3 pide el
         * bridge, desde acá el pump usa los streams de USART3. */
        bool bridged = false;
        while (!bridged && (n = xStreamBufferReceive(s_aux_rx_stream, buf, sizeof buf, 0)) > 0) {
            for (size_t i = 0; i < n; i++) {
                uplink_feed_port(&s_uplink, PORT_AUX, buf[i], now);
#ifdef USE_HOVERBOARD
                if (hover_service_bridge_active()) {
                    s_bridge_port = PORT_AUX;
                    bridged = true;
                    break;   /* lo que siga lo descarta; la S3 espera */
                }
#endif
            }
        }
        if (bridged) {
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
#if LINK_AUX_USART3
    s_aux_rx_stream = xStreamBufferCreate(AUX_RX_STREAM_BYTES, 1);
    s_aux_tx_stream = xStreamBufferCreate(AUX_TX_STREAM_BYTES, 1);
    configASSERT(s_aux_rx_stream != NULL);
    configASSERT(s_aux_tx_stream != NULL);
    uart3_init(s_aux_rx_stream, s_aux_tx_stream);
#endif

    s_services[0] = sys_service();     /* registration order defines the */
    s_services[1] = motion_service();  /* TM_STATE field order            */
#ifdef USE_HOVERBOARD
    s_services[2] = hover_service();   /* after motion: sends its outputs */
#endif
    registry_init(&s_registry, s_services, SERVICE_COUNT);
    registry_init_all(&s_registry);

    uplink_init(&s_uplink, &s_registry);
#if LINK_AUX_USART3
    /* La S3 manda: mientras ella maneja (repite la orden cada 100 ms), lo que diga la
     * ESP32-CAM sobre armar o velocidad no cuenta. La cámara repite "throttle 0" cada
     * 100 ms aunque nadie maneje por ella, y pisaba las órdenes de la S3. */
    uplink_set_master(&s_uplink, PORT_AUX, UPLINK_MASTER_HOLD_MS);
#endif
    s_link = link_uart_make(s_tx_stream);
#if LINK_AUX_USART3
    s_aux_link = link_uart3_make();
    link_fanout_init(&s_tm_fanout);
    link_fanout_add(&s_tm_fanout, &s_link);
    link_fanout_add(&s_tm_fanout, &s_aux_link);
    s_tm_link = link_fanout_make(&s_tm_fanout);
    downlink_init(&s_downlink, &s_registry, &s_uplink, &s_tm_link);
#else
    downlink_init(&s_downlink, &s_registry, &s_uplink, &s_link);
#endif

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
