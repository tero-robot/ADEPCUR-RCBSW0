#include "rover_core/hover_link.h"

#include "rover_core/protocol.h"

static int16_t rd_i16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint16_t rd_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t to_milli(float t)
{
    if (t > 1.0f) {
        t = 1.0f;
    } else if (t < -1.0f) {
        t = -1.0f;
    }
    float m = t * (float)THROTTLE_SCALE;
    return (int16_t)(m >= 0.0f ? m + 0.5f : m - 0.5f);
}

/* Shortest signed step between two modulo-N counter readings. Valid while the
 * wheel moves less than N/2 ticks between samples: at 20 ms per feedback that
 * is 4500 ticks = 5 wheel turns in 20 ms, far beyond anything physical. */
static int32_t odom_delta(uint16_t now, uint16_t prev)
{
    int32_t d = (int32_t)now - (int32_t)prev;
    if (d > HOVER_ODOM_MODULO / 2) {
        d -= HOVER_ODOM_MODULO;
    } else if (d < -(HOVER_ODOM_MODULO / 2)) {
        d += HOVER_ODOM_MODULO;
    }
    return d;
}

void hover_link_init(hover_link_t *h, uint32_t timeout_ms)
{
    frame_decoder_init(&h->dec);
    h->fb = (hover_feedback_t){0};
    h->have_fb = false;
    h->link_ok = false;
    h->last_fb_ms = 0;
    h->timeout_ms = timeout_ms;
    h->odom_init = false;
    h->odom_prev_l = 0;
    h->odom_prev_r = 0;
    h->odom_total_l = 0;
    h->odom_total_r = 0;
    h->fb_count = 0;
    h->bad_count = 0;
}

size_t hover_link_encode_drive(uint8_t *out, size_t cap, bool enable, float left, float right)
{
    const int16_t l = to_milli(left);
    const int16_t r = to_milli(right);
    const uint8_t payload[TC_HOVER_DRIVE_LEN] = {
        TC_HOVER_DRIVE,
        enable ? HOVER_DRIVE_F_ENABLE : 0u,
        (uint8_t)((uint16_t)l & 0xFFu), (uint8_t)((uint16_t)l >> 8),
        (uint8_t)((uint16_t)r & 0xFFu), (uint8_t)((uint16_t)r >> 8),
    };
    return frame_encode(out, cap, payload, sizeof payload);
}

static void accept_feedback(hover_link_t *h, const uint8_t *p, uint32_t now_ms)
{
    hover_feedback_t fb;
    fb.flags    = p[1];
    fb.err_l    = p[2];
    fb.err_r    = p[3];
    fb.speed_l  = rd_i16(&p[4]);
    fb.speed_r  = rd_i16(&p[6]);
    fb.odom_l   = rd_u16(&p[8]);
    fb.odom_r   = rd_u16(&p[10]);
    fb.bat_cv   = rd_u16(&p[12]);
    fb.temp_dc  = rd_i16(&p[14]);
    fb.curr_l   = rd_i16(&p[16]);
    fb.curr_r   = rd_i16(&p[18]);
    fb.rx_count = p[20];

    if (fb.odom_l >= HOVER_ODOM_MODULO || fb.odom_r >= HOVER_ODOM_MODULO) {
        h->bad_count++;          /* out-of-range counter: don't poison totals */
        return;
    }

    if (h->odom_init) {
        h->odom_total_l += odom_delta(fb.odom_l, h->odom_prev_l);
        h->odom_total_r += odom_delta(fb.odom_r, h->odom_prev_r);
    }
    /* First frame only sets the reference: the hoverboard may have booted
     * long before us, its absolute counter value means nothing here. */
    h->odom_prev_l = fb.odom_l;
    h->odom_prev_r = fb.odom_r;
    h->odom_init = true;

    h->fb = fb;
    h->have_fb = true;
    h->link_ok = true;
    h->last_fb_ms = now_ms;
    h->fb_count++;
}

bool hover_link_feed(hover_link_t *h, uint8_t b, uint32_t now_ms)
{
    const uint8_t *payload;
    size_t len;
    if (!frame_decoder_push(&h->dec, b, &payload, &len)) {
        return false;
    }
    if (len != TM_HOVER_FB_LEN || payload[0] != TM_HOVER_FB) {
        h->bad_count++;
        return false;
    }
    accept_feedback(h, payload, now_ms);
    return true;
}

void hover_link_tick(hover_link_t *h, uint32_t now_ms)
{
    if (!h->have_fb) {
        h->link_ok = false;
        return;
    }
    /* unsigned subtraction stays correct across a tick rollover */
    h->link_ok = (now_ms - h->last_fb_ms) < h->timeout_ms;
}

void hover_link_publish(const hover_link_t *h, tlm_writer_t *w)
{
    const bool live = h->link_ok;
    tlm_put_u8(w, live ? 1u : 0u);
    tlm_put_u8(w, live ? h->fb.flags : 0u);
    tlm_put_u8(w, live ? (uint8_t)((h->fb.err_l & 0x0Fu) | ((h->fb.err_r & 0x0Fu) << 4)) : 0u);
    tlm_put_i16(w, live ? h->fb.speed_l : 0);
    tlm_put_i16(w, live ? h->fb.speed_r : 0);
    tlm_put_i32(w, h->odom_total_l);
    tlm_put_i32(w, h->odom_total_r);
    tlm_put_u16(w, h->fb.bat_cv);
    tlm_put_i16(w, h->fb.temp_dc);
}
