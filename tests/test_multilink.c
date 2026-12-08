/* Varios links de tierra (Blue Pill: USART1 al ESP32-CAM + USART3 a la ESP32-S3):
 * un decodificador por puerto, mismo registry, failsafe común y TM_STATE por
 * todos los links (link_fanout). */
#include "check.h"

#include "rover_core/downlink.h"
#include "rover_core/frame.h"
#include "rover_core/link.h"
#include "rover_core/link_fanout.h"
#include "rover_core/motion_control.h"
#include "rover_core/protocol.h"
#include "rover_core/registry.h"
#include "rover_core/service.h"
#include "rover_core/status.h"
#include "rover_core/uplink.h"

#include <string.h>

#define FAILSAFE_MS 1000u

/* ---- link de prueba: sólo TX, con capacidad limitable ----------------- */
typedef struct {
    uint8_t tx[256];
    size_t  tx_len;
    size_t  cap;      /* frame entero o nada, como link_uart en el target */
} mock_tx_t;

static void mock_write(void *ctx, const uint8_t *data, size_t len)
{
    mock_tx_t *m = ctx;
    if (m->tx_len + len > m->cap) {
        return;
    }
    memcpy(m->tx + m->tx_len, data, len);
    m->tx_len += len;
}

static int mock_read(void *ctx)
{
    (void)ctx;
    return -1;
}

static size_t make_frame(uint8_t *out, const uint8_t *payload, size_t len)
{
    return frame_encode(out, FRAME_MAX_SIZE, payload, len);
}

static void feed(uplink_t *u, unsigned port, const uint8_t *b, size_t n, uint32_t now)
{
    for (size_t i = 0; i < n; i++) {
        uplink_feed_port(u, port, b[i], now);
    }
}

/* ---- servicios: sys (TC_BOOT_ENTER cuenta) + motion ------------------- */
static int g_boot_enter_calls;
static int g_led;

static int sys_on_command(service_t *self, const command_t *cmd, uint32_t now_ms)
{
    (void)self;
    (void)now_ms;
    if (cmd->opcode == TC_BOOT_ENTER) {
        g_boot_enter_calls++;
        return ROVER_OK;
    }
    if (cmd->opcode == TC_LED) {
        uint8_t s;
        if (!command_read_u8(cmd, 0, &s)) {
            return ROVER_ERR_ARGS;
        }
        g_led = s;
        return ROVER_OK;
    }
    return ROVER_NOT_HANDLED;
}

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

/* Filtro del puerto auxiliar: sin comandos de mantenimiento. */
static bool aux_allow(uint8_t opcode)
{
    return opcode != TC_BOOT_ENTER && opcode != TC_HOVER_BRIDGE;
}

static int count_frames(const mock_tx_t *m, uint8_t *last, size_t *last_len)
{
    frame_decoder_t d;
    frame_decoder_init(&d);
    int frames = 0;
    for (size_t i = 0; i < m->tx_len; i++) {
        const uint8_t *pl;
        size_t len;
        if (frame_decoder_push(&d, m->tx[i], &pl, &len)) {
            frames++;
            memcpy(last, pl, len);
            *last_len = len;
        }
    }
    return frames;
}

static void run_tests(void)
{
    static const service_vtable_t sys_vt = {.on_command = sys_on_command};
    static const service_vtable_t motion_vt = {
        .on_command = motion_on_command, .tick = motion_tick, .publish = motion_publish,
    };
    motion_control_t motion;
    motion_control_init(&motion, FAILSAFE_MS);
    service_t sys_svc = {.name = "sys", .vt = &sys_vt, .state = NULL};
    service_t motion_svc = {.name = "motion", .vt = &motion_vt, .state = &motion};
    service_t *items[] = {&sys_svc, &motion_svc};
    registry_t reg;
    registry_init(&reg, items, 2);

    uplink_t up;
    uplink_init(&up, &reg);
    uplink_set_filter(&up, 1, aux_allow);

    uint8_t fa[FRAME_MAX_SIZE], fb[FRAME_MAX_SIZE];

    /* --- 1. Bytes intercalados de dos UART: cada decoder arma su frame. --- */
    size_t na = make_frame(fa, (const uint8_t[]){TC_LED, 0x01}, 2);
    size_t nb = make_frame(fb, (const uint8_t[]){TC_ARM, 0x01}, 2);
    CHECK_EQ(na, nb);
    for (size_t i = 0; i < na; i++) {
        uplink_feed_port(&up, 0, fa[i], 10);
        uplink_feed_port(&up, 1, fb[i], 10);
    }
    CHECK_EQ(g_led, 1);
    CHECK(motion.armed);
    CHECK_EQ(up.dec[0].frames_ok, 1);
    CHECK_EQ(up.dec[1].frames_ok, 1);
    CHECK_EQ(up.dec[0].error_count, 0);
    CHECK_EQ(up.dec[1].error_count, 0);

    /* Contraprueba: el mismo intercalado en UN decoder no da ningún frame. */
    {
        uplink_t one;
        uplink_init(&one, &reg);
        for (size_t i = 0; i < na; i++) {
            uplink_feed_port(&one, 0, fa[i], 10);
            uplink_feed_port(&one, 0, fb[i], 10);
        }
        CHECK_EQ(one.dec[0].frames_ok, 0);
    }

    /* Un puerto fuera de rango se ignora sin romper nada. */
    feed(&up, UPLINK_PORTS, fa, na, 10);

    /* --- 2. Filtro: TC_BOOT_ENTER rechazado en el puerto 1, aceptado en 0. --- */
    const uint8_t boot[] = {TC_BOOT_ENTER, 0xE0, 0xAD, 0x07, 0xB0};
    na = make_frame(fa, boot, sizeof boot);
    feed(&up, 1, fa, na, 20);
    CHECK_EQ(g_boot_enter_calls, 0);
    CHECK_EQ(up.last_status, ROVER_ERR_UNKNOWN_CMD);
    feed(&up, 0, fa, na, 20);
    CHECK_EQ(g_boot_enter_calls, 1);
    CHECK_EQ(up.last_status, ROVER_OK);

    /* --- 3. Throttle por el puerto 1 (S3) y failsafe común. --- */
    const uint8_t thr[] = {TC_SET_THROTTLE, 0xF4, 0x01, 0x06, 0xFF}; /* 500, -250 */
    nb = make_frame(fb, thr, sizeof thr);
    feed(&up, 1, fb, nb, 1000);
    CHECK_EQ(up.last_status, ROVER_OK);
    motion_control_tick(&motion, 1000);
    CHECK((int)(motion_control_output_l(&motion) * 1000.0f) == 500);

    /* Sin SET_THROTTLE por ningún link: a cero tras FAILSAFE_MS. */
    motion_control_tick(&motion, 1000 + FAILSAFE_MS - 1);
    CHECK(!motion.failsafe_active);
    motion_control_tick(&motion, 1000 + FAILSAFE_MS);
    CHECK(motion.failsafe_active);
    CHECK(motion_control_output_l(&motion) == 0.0f);
    CHECK(motion_control_output_r(&motion) == 0.0f);

    /* Un comando fresco por el puerto 0 (CAM) reanuda; luego el 1 lo mantiene. */
    feed(&up, 0, fb, nb, 3000);
    CHECK(!motion.failsafe_active);
    CHECK((int)(motion_control_output_l(&motion) * 1000.0f) == 500);
    for (uint32_t t = 3100; t <= 5000; t += 100) {
        feed(&up, 1, fb, nb, t);
        motion_control_tick(&motion, t);
        CHECK(!motion.failsafe_active);
    }
    /* Corte total de los dos links: failsafe otra vez. */
    motion_control_tick(&motion, 5000 + FAILSAFE_MS);
    CHECK(motion.failsafe_active);
    CHECK(motion_control_output_l(&motion) == 0.0f);

    /* --- 4. TM_STATE por los dos links (fan-out). --- */
    mock_tx_t cam = {.cap = sizeof cam.tx};
    mock_tx_t s3 = {.cap = sizeof s3.tx};
    link_t l_cam = {.ctx = &cam, .write = mock_write, .read_byte = mock_read};
    link_t l_s3 = {.ctx = &s3, .write = mock_write, .read_byte = mock_read};
    link_fanout_t fan;
    link_fanout_init(&fan);
    CHECK(link_fanout_add(&fan, &l_cam));
    CHECK(link_fanout_add(&fan, &l_s3));
    CHECK(!link_fanout_add(&fan, &l_s3));   /* lleno (LINK_FANOUT_MAX = 2) */
    CHECK(!link_fanout_add(&fan, NULL));
    link_t out = link_fanout_make(&fan);
    CHECK_EQ(link_read_byte(&out), -1);

    downlink_t down;
    downlink_init(&down, &reg, &up, &out);
    downlink_publish(&down, 7000);

    uint8_t tm_cam[FRAME_PAYLOAD_BUF], tm_s3[FRAME_PAYLOAD_BUF];
    size_t len_cam = 0, len_s3 = 0;
    CHECK_EQ(count_frames(&cam, tm_cam, &len_cam), 1);
    CHECK_EQ(count_frames(&s3, tm_s3, &len_s3), 1);
    CHECK_EQ(len_cam, len_s3);
    CHECK(memcmp(tm_cam, tm_s3, len_cam) == 0);
    CHECK_EQ(tm_cam[0], TM_STATE);
    CHECK_EQ(tm_cam[1], 7);                 /* OBT */
    CHECK_EQ(tm_cam[5], ROVER_OK);          /* last status compartido */

    /* Un link lleno descarta el frame entero sin afectar al otro. */
    cam.tx_len = 0;
    s3.tx_len = 0;
    s3.cap = 10;
    downlink_publish(&down, 8000);
    CHECK_EQ(count_frames(&cam, tm_cam, &len_cam), 1);
    CHECK_EQ(s3.tx_len, 0);

    /* --- La S3 (puerto 1) enmascara a la cámara (puerto 0) mientras maneja. --- */
    {
        motion_control_t m2;
        motion_control_init(&m2, FAILSAFE_MS);
        service_t m2_svc = {.name = "motion", .vt = &motion_vt, .state = &m2};
        service_t *it2[] = {&m2_svc};
        registry_t reg2;
        registry_init(&reg2, it2, 1);
        uplink_t u2;
        uplink_init(&u2, &reg2);
        uplink_set_master(&u2, 1, 1000);

        uint8_t arm[FRAME_MAX_SIZE], des[FRAME_MAX_SIZE], ade[FRAME_MAX_SIZE], cero[FRAME_MAX_SIZE];
        const size_t n_arm = make_frame(arm, (const uint8_t[]){TC_ARM, 1}, 2);
        const size_t n_des = make_frame(des, (const uint8_t[]){TC_ARM, 0}, 2);
        const size_t n_ade = make_frame(ade, (const uint8_t[]){TC_SET_THROTTLE, 0xF4, 0x01, 0xF4, 0x01}, 5);   /* 500, 500 */
        const size_t n_cero = make_frame(cero, (const uint8_t[]){TC_SET_THROTTLE, 0, 0, 0, 0}, 5);

        /* Sin la S3, la cámara maneja como siempre. */
        feed(&u2, 0, arm, n_arm, 100);
        feed(&u2, 0, ade, n_ade, 110);
        CHECK(motion_control_output_l(&m2) > 0.4f);
        feed(&u2, 0, des, n_des, 120);
        CHECK(motion_control_output_l(&m2) == 0.0f);

        /* La S3 arma y avanza; los "throttle 0" de la cámara ya no frenan. */
        feed(&u2, 1, arm, n_arm, 1000);
        for (uint32_t t = 1000; t < 3000; t += 100) {
            feed(&u2, 1, ade, n_ade, t);
            feed(&u2, 0, cero, n_cero, t + 50);
            CHECK(motion_control_output_l(&m2) > 0.4f);
        }
        /* Tampoco puede armar ni cambia el estado del último comando... */
        u2.last_status = 77;
        feed(&u2, 0, arm, n_arm, 2960);
        CHECK_EQ(u2.last_status, 77);
        /* ...pero desarmar (parar) se puede desde cualquier lado. */
        feed(&u2, 0, des, n_des, 2970);
        CHECK(motion_control_output_l(&m2) == 0.0f);

        /* La S3 se calla 1 s: la cámara vuelve a poder manejar. */
        feed(&u2, 0, arm, n_arm, 2900 + 999);
        feed(&u2, 0, ade, n_ade, 2900 + 999);
        CHECK(motion_control_output_l(&m2) == 0.0f);
        feed(&u2, 0, arm, n_arm, 3900);
        feed(&u2, 0, ade, n_ade, 3900);
        CHECK(motion_control_output_l(&m2) > 0.4f);
        feed(&u2, 0, des, n_des, 3910);

        /* TC_LINK_MASK(1) desde la S3: la cámara no maneja aunque la S3 esté callada. */
        uint8_t tapar[FRAME_MAX_SIZE], destapar[FRAME_MAX_SIZE];
        const size_t n_tapar = make_frame(tapar, (const uint8_t[]){TC_LINK_MASK, 1}, 2);
        const size_t n_destapar = make_frame(destapar, (const uint8_t[]){TC_LINK_MASK, 0}, 2);
        feed(&u2, 0, tapar, n_tapar, 10000);                /* la cámara no puede pedirlo */
        CHECK_EQ(u2.last_status, ROVER_ERR_UNKNOWN_CMD);
        feed(&u2, 0, arm, n_arm, 10010);
        feed(&u2, 0, ade, n_ade, 10010);
        CHECK(motion_control_output_l(&m2) > 0.4f);
        feed(&u2, 0, des, n_des, 10020);
        feed(&u2, 1, tapar, n_tapar, 11000);
        CHECK_EQ(u2.last_status, ROVER_OK);
        feed(&u2, 0, arm, n_arm, 13000);
        feed(&u2, 0, ade, n_ade, 13000);
        CHECK(motion_control_output_l(&m2) == 0.0f);
        /* Vence a los 3 s si la S3 no lo repite... */
        feed(&u2, 0, arm, n_arm, 14000);
        feed(&u2, 0, ade, n_ade, 14000);
        CHECK(motion_control_output_l(&m2) > 0.4f);
        feed(&u2, 0, des, n_des, 14010);
        /* ...y TC_LINK_MASK(0) lo saca en el momento. */
        feed(&u2, 1, tapar, n_tapar, 20000);
        feed(&u2, 1, destapar, n_destapar, 20100);
        feed(&u2, 0, arm, n_arm, 20200);
        feed(&u2, 0, ade, n_ade, 20200);
        CHECK(motion_control_output_l(&m2) > 0.4f);
    }
}

TEST_MAIN()
