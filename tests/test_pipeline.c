#include "check.h"

#include "rover_core/downlink.h"
#include "rover_core/frame.h"
#include "rover_core/link.h"
#include "rover_core/motion_control.h"
#include "rover_core/protocol.h"
#include "rover_core/registry.h"
#include "rover_core/service.h"
#include "rover_core/status.h"
#include "rover_core/uplink.h"

#include <string.h>

/* ------------------------------------------------------------------ *
 * Mock link: a RAM byte pipe standing in for the UART.
 * ------------------------------------------------------------------ */
typedef struct {
    uint8_t rx[512];   /* bytes the firmware will "receive" */
    size_t  rx_len;
    size_t  rx_pos;
    uint8_t tx[512];   /* bytes the firmware "transmits"    */
    size_t  tx_len;
} mock_link_t;

static void mock_write(void *ctx, const uint8_t *data, size_t len)
{
    mock_link_t *m = ctx;
    for (size_t i = 0; i < len && m->tx_len < sizeof m->tx; i++) {
        m->tx[m->tx_len++] = data[i];
    }
}

static int mock_read(void *ctx)
{
    mock_link_t *m = ctx;
    if (m->rx_pos < m->rx_len) {
        return m->rx[m->rx_pos++];
    }
    return -1;
}

static void mock_push_frame(mock_link_t *m, const uint8_t *payload, size_t len)
{
    uint8_t frame[FRAME_MAX_SIZE];
    size_t n = frame_encode(frame, sizeof frame, payload, len);
    memcpy(m->rx + m->rx_len, frame, n);
    m->rx_len += n;
}

/* ------------------------------------------------------------------ *
 * A minimal "sys" service (LED) built the same way the target one is.
 * ------------------------------------------------------------------ */
typedef struct { uint8_t led; } sys_state_t;

static int sys_on_command(service_t *self, const command_t *cmd, uint32_t now_ms)
{
    (void)now_ms;
    if (cmd->opcode != TC_LED) {
        return ROVER_NOT_HANDLED;
    }
    uint8_t state;
    if (!command_read_u8(cmd, 0, &state)) {
        return ROVER_ERR_ARGS;
    }
    ((sys_state_t *)self->state)->led = state ? 1 : 0;
    return ROVER_OK;
}

static void sys_publish(service_t *self, tlm_writer_t *w)
{
    tlm_put_u8(w, ((sys_state_t *)self->state)->led);
}

/* ------------------------------------------------------------------ *
 * A "motion" service wrapping the host-tested motion_control core.
 * ------------------------------------------------------------------ */
static int motion_on_command(service_t *self, const command_t *cmd, uint32_t now_ms)
{
    return motion_control_on_command(self->state, cmd, now_ms);
}
static void motion_tick(service_t *self, uint32_t now_ms)
{
    motion_control_tick(self->state, now_ms);
}
static void motion_publish(service_t *self, tlm_writer_t *w)
{
    motion_control_publish(self->state, w);
}

/* Decode the single TM frame the downlink emitted into out_payload. */
static int decode_one_tm(const mock_link_t *m, uint8_t *out, size_t *out_len)
{
    frame_decoder_t d;
    frame_decoder_init(&d);
    int frames = 0;
    for (size_t i = 0; i < m->tx_len; i++) {
        const uint8_t *pl;
        size_t len;
        if (frame_decoder_push(&d, m->tx[i], &pl, &len)) {
            frames++;
            memcpy(out, pl, len);
            *out_len = len;
        }
    }
    return frames;
}

static void run_tests(void)
{
    /* Wire up services exactly like the firmware does. */
    static const service_vtable_t sys_vt = {
        .on_command = sys_on_command, .publish = sys_publish,
    };
    static const service_vtable_t motion_vt = {
        .on_command = motion_on_command, .tick = motion_tick, .publish = motion_publish,
    };

    sys_state_t sys = {0};
    motion_control_t motion;
    motion_control_init(&motion, 0);

    service_t sys_svc = {.name = "sys", .vt = &sys_vt, .state = &sys};
    service_t motion_svc = {.name = "motion", .vt = &motion_vt, .state = &motion};
    service_t *items[] = {&sys_svc, &motion_svc};

    registry_t reg;
    registry_init(&reg, items, 2);

    uplink_t up;
    uplink_init(&up, &reg);

    mock_link_t link_ctx = {0};
    link_t link = {.ctx = &link_ctx, .write = mock_write, .read_byte = mock_read};

    downlink_t down;
    downlink_init(&down, &reg, &up, &link);

    /* --- Before any command: status should read NONE. --- */
    downlink_publish(&down, 0);
    uint8_t tm[FRAME_PAYLOAD_BUF];
    size_t tm_len = 0;
    CHECK_EQ(decode_one_tm(&link_ctx, tm, &tm_len), 1);
    CHECK_EQ(tm[0], TM_STATE);
    CHECK_EQ(tm[5], TM_STATUS_NONE);
    CHECK_EQ(tm_len, 13);

    /* --- Send LED on, ARM, SET_THROTTLE via the mock link. --- */
    link_ctx.tx_len = 0;
    mock_push_frame(&link_ctx, (const uint8_t[]){TC_LED, 0x01}, 2);
    mock_push_frame(&link_ctx, (const uint8_t[]){TC_ARM, 0x01}, 2);
    /* SET_THROTTLE 500, -250 */
    mock_push_frame(&link_ctx,
        (const uint8_t[]){TC_SET_THROTTLE, 0xF4, 0x01, 0x06, 0xFF}, 5);

    uplink_pump(&up, &link, 42000);
    CHECK(up.have_status);
    CHECK_EQ(up.last_status, ROVER_OK);

    /* --- Publish telemetry at OBT = 42 s and verify every field. --- */
    downlink_publish(&down, 42000);
    CHECK_EQ(decode_one_tm(&link_ctx, tm, &tm_len), 1);
    CHECK_EQ(tm_len, 13);
    CHECK_EQ(tm[0], TM_STATE);
    uint32_t obt = tm[1] | (tm[2] << 8) | (tm[3] << 16) | ((uint32_t)tm[4] << 24);
    CHECK_EQ(obt, 42);
    CHECK_EQ(tm[5], ROVER_OK);   /* last status */
    CHECK_EQ(tm[6], 1);          /* LED on */
    CHECK_EQ(tm[7], 1);          /* armed */
    CHECK_EQ(tm[8], 0);          /* failsafe off */
    int16_t thr_l = (int16_t)(tm[9] | (tm[10] << 8));
    int16_t thr_r = (int16_t)(tm[11] | (tm[12] << 8));
    CHECK_EQ(thr_l, 500);
    CHECK_EQ(thr_r, -250);

    /* --- An unknown opcode is reported as UNKNOWN_CMD. --- */
    link_ctx.rx_len = link_ctx.rx_pos = 0;
    mock_push_frame(&link_ctx, (const uint8_t[]){0x7E, 0x00}, 2);
    uplink_pump(&up, &link, 43000);
    CHECK_EQ(up.last_status, ROVER_ERR_UNKNOWN_CMD);

    /* --- SET_THROTTLE while it would be out of range -> RANGE, and the
     *     previously applied throttle is preserved. --- */
    link_ctx.rx_len = link_ctx.rx_pos = 0;
    mock_push_frame(&link_ctx,
        (const uint8_t[]){TC_SET_THROTTLE, 0xFF, 0x7F, 0x00, 0x00}, 5); /* 32767 */
    uplink_pump(&up, &link, 44000);
    CHECK_EQ(up.last_status, ROVER_ERR_RANGE);
    CHECK((int)(motion_control_output_l(&motion) * 1000.0f + 0.5f) == 500);
}

TEST_MAIN()
