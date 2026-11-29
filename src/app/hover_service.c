#include "app/hover_service.h"

#include "FreeRTOS.h"
#include "stream_buffer.h"
#include "task.h"
#include "board/mcu.h"

#include "app/motion_service.h"
#include "board/config.h"
#include "drivers/hover_uart.h"
#include "rover_core/hover_link.h"
#include "rover_core/command.h"
#include "rover_core/protocol.h"
#include "rover_core/status.h"

#define HOVER_RX_STREAM_BYTES 256   /* > 9 feedback frames (26 B), or bootloader replies in bridge mode */
#define HOVER_TX_STREAM_BYTES 512   /* bridge mode forwards whole 138 B bootloader WRITE frames */

typedef struct {
    hover_link_t         link;
    StreamBufferHandle_t rx;
    StreamBufferHandle_t tx;
    uint32_t             last_tx_ms;
    int16_t              last_l;     /* last sent command, milli-units */
    int16_t              last_r;
    bool                 last_en;
    bool                 sent_once;
} hover_state_t;

static hover_state_t s_hover;
static volatile bool s_bridge;

static int16_t milli(float t)
{
    return (int16_t)(t * (float)THROTTLE_SCALE);
}

static void hover_init(service_t *self)
{
    (void)self;
    hover_link_init(&s_hover.link, HOVER_LINK_TIMEOUT_MS);
    s_hover.rx = xStreamBufferCreate(HOVER_RX_STREAM_BYTES, 1);
    s_hover.tx = xStreamBufferCreate(HOVER_TX_STREAM_BYTES, 1);
    configASSERT(s_hover.rx != NULL);
    configASSERT(s_hover.tx != NULL);
    s_hover.sent_once = false;
    hover_uart_init(s_hover.rx, s_hover.tx);
}

static void hover_tick(service_t *self, uint32_t now_ms)
{
    (void)self;

    /* 1. Feedback from the ESC. */
    uint8_t buf[32];
    size_t n;
    while ((n = xStreamBufferReceive(s_hover.rx, buf, sizeof buf, 0)) > 0) {
        for (size_t i = 0; i < n; i++) {
            hover_link_feed(&s_hover.link, buf[i], now_ms);
        }
    }
    hover_link_tick(&s_hover.link, now_ms);

    /* 2. Command to the ESC. motion_control already applied arming and the
     * comms-loss failsafe: outputs are 0 unless armed and fed. ENABLE follows
     * ARM, so disarming de-energises the motors (freewheel) instead of having
     * the FOC actively hold zero. */
    const motion_control_t *m = motion_service_state();
    const bool  en = m->armed;
    const float l  = motion_control_output_l(m);
    const float r  = motion_control_output_r(m);

    const bool changed = !s_hover.sent_once || en != s_hover.last_en ||
                         milli(l) != s_hover.last_l || milli(r) != s_hover.last_r;
    /* The control loop also wakes on every ground byte, so without this gate
     * we'd send on each wake. Periodic refresh keeps the ESC's own RX timeout
     * (~0.8 s) fed; a change goes out at once for low latency. */
    if (!changed && (now_ms - s_hover.last_tx_ms) < CONTROL_TICK_MS) {
        return;
    }

    uint8_t frame[3 + TC_HOVER_DRIVE_LEN + 2];
    size_t len = hover_link_encode_drive(frame, sizeof frame, en, l, r);
    if (len > 0 && hover_uart_write(frame, len)) {
        s_hover.last_tx_ms = now_ms;
        s_hover.last_en = en;
        s_hover.last_l = milli(l);
        s_hover.last_r = milli(r);
        s_hover.sent_once = true;
    }
}

static int hover_on_command(service_t *self, const command_t *cmd, uint32_t now_ms)
{
    (void)self;
    (void)now_ms;
    if (cmd->opcode != TC_HOVER_BRIDGE) {
        return ROVER_NOT_HANDLED;
    }
    uint32_t key;
    if (!command_read_u32(cmd, 0, &key)) {
        return ROVER_ERR_ARGS;
    }
    if (key != BOOT_ENTER_KEY) {
        return ROVER_ERR_RANGE;
    }
    /* Motors first: disarm, and stop feeding TC_HOVER_DRIVE (the pump replaces
     * hover_tick), so the hoverboard's own 0.8 s RX timeout de-energises it even
     * before the ESP32 sends it to its bootloader. */
    motion_service_disarm();
    xStreamBufferReset(s_hover.rx);
    s_bridge = true;
    return ROVER_OK;
}

bool hover_service_bridge_active(void)
{
    return s_bridge;
}

void hover_service_bridge_pump(StreamBufferHandle_t ground_rx, hover_ground_write_t ground_write)
{
    static TickType_t last_ground = 0;
    if (last_ground == 0) {
        last_ground = xTaskGetTickCount();
    }
    uint8_t buf[64];

    /* ground -> hoverboard. Block briefly when there's nothing, so this loop
     * doesn't spin; push in pieces as the TX stream frees up. */
    size_t n = xStreamBufferReceive(ground_rx, buf, sizeof buf, pdMS_TO_TICKS(2));
    if (n > 0) {
        last_ground = xTaskGetTickCount();
        size_t off = 0;
        while (off < n) {
            size_t room = xStreamBufferSpacesAvailable(s_hover.tx);
            size_t k = (n - off) < room ? (n - off) : room;
            if (k > 0 && hover_uart_write(&buf[off], k)) {
                off += k;
            } else {
                vTaskDelay(1);
            }
        }
    }

    /* hoverboard -> ground */
    while ((n = xStreamBufferReceive(s_hover.rx, buf, sizeof buf, 0)) > 0) {
        for (int tries = 0; tries < 20 && !ground_write(buf, n); tries++) {
            vTaskDelay(1);
        }
    }

    if ((xTaskGetTickCount() - last_ground) > pdMS_TO_TICKS(HOVER_BRIDGE_IDLE_MS)) {
        NVIC_SystemReset();   /* back to normal operation, from a clean state */
    }
}

static void hover_publish(service_t *self, tlm_writer_t *w)
{
    (void)self;
    hover_link_publish(&s_hover.link, w);
}

service_t *hover_service(void)
{
    static const service_vtable_t vt = {
        .init = hover_init,
        .tick = hover_tick,
        .on_command = hover_on_command,
        .publish = hover_publish,
    };
    static service_t svc = {.name = "hover", .vt = &vt, .state = &s_hover};
    return &svc;
}
