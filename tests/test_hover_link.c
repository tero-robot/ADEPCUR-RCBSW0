#include "check.h"

#include "rover_core/crc8.h"
#include "rover_core/frame.h"
#include "rover_core/hover_link.h"
#include "rover_core/protocol.h"

#include <string.h>

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

/* Build a TM_HOVER_FB payload the way the hoverboard does. */
static void make_fb(uint8_t *p, uint8_t flags, int16_t sl, int16_t sr,
                    uint16_t ol, uint16_t or_, uint16_t bat, int16_t temp)
{
    memset(p, 0, TM_HOVER_FB_LEN);
    p[0] = TM_HOVER_FB;
    p[1] = flags;
    p[2] = 0;           /* err_l */
    p[3] = 0;           /* err_r */
    put16(&p[4], (uint16_t)sl);
    put16(&p[6], (uint16_t)sr);
    put16(&p[8], ol);
    put16(&p[10], or_);
    put16(&p[12], bat);
    put16(&p[14], (uint16_t)temp);
    put16(&p[16], (uint16_t)-150);
    put16(&p[18], 275);
    p[20] = 42;
}

static int feed_frame(hover_link_t *h, const uint8_t *payload, size_t len, uint32_t now)
{
    uint8_t frame[FRAME_MAX_SIZE];
    size_t n = frame_encode(frame, sizeof frame, payload, len);
    int accepted = 0;
    for (size_t i = 0; i < n; i++) {
        accepted += hover_link_feed(h, frame[i], now) ? 1 : 0;
    }
    return accepted;
}

static void test_encode_drive(void)
{
    uint8_t out[32];
    size_t n = hover_link_encode_drive(out, sizeof out, true, 0.5f, -0.25f);
    CHECK_EQ(n, 3 + TC_HOVER_DRIVE_LEN + 2);
    CHECK_EQ(out[0], FRAME_SYNC0);
    CHECK_EQ(out[1], FRAME_SYNC1);
    CHECK_EQ(out[2], TC_HOVER_DRIVE_LEN);
    CHECK_EQ(out[3], TC_HOVER_DRIVE);
    CHECK_EQ(out[4], HOVER_DRIVE_F_ENABLE);
    CHECK_EQ((int16_t)(out[5] | (out[6] << 8)), 500);
    CHECK_EQ((int16_t)(out[7] | (out[8] << 8)), -250);
    CHECK_EQ(out[9], crc8(&out[3], TC_HOVER_DRIVE_LEN));
    CHECK_EQ(out[10], FRAME_TERMINATOR);

    /* clamping + disable flag */
    n = hover_link_encode_drive(out, sizeof out, false, 3.0f, -7.0f);
    CHECK_EQ(out[4], 0);
    CHECK_EQ((int16_t)(out[5] | (out[6] << 8)), 1000);
    CHECK_EQ((int16_t)(out[7] | (out[8] << 8)), -1000);

    /* too-small buffer is refused, not overrun */
    CHECK_EQ(hover_link_encode_drive(out, 5, true, 0.0f, 0.0f), 0);
}

static void test_decode_feedback(void)
{
    hover_link_t h;
    hover_link_init(&h, 200);
    CHECK(!h.link_ok);

    uint8_t p[TM_HOVER_FB_LEN];
    make_fb(p, HOVER_FB_F_ENABLED, 120, -35, 100, 200, 3912, 312);
    CHECK_EQ(feed_frame(&h, p, sizeof p, 1000), 1);
    CHECK(h.link_ok);
    CHECK_EQ(h.fb.flags, HOVER_FB_F_ENABLED);
    CHECK_EQ(h.fb.speed_l, 120);
    CHECK_EQ(h.fb.speed_r, -35);
    CHECK_EQ(h.fb.bat_cv, 3912);
    CHECK_EQ(h.fb.temp_dc, 312);
    CHECK_EQ(h.fb.curr_l, -150);
    CHECK_EQ(h.fb.curr_r, 275);
    CHECK_EQ(h.fb.rx_count, 42);
    CHECK_EQ(h.fb_count, 1);

    /* first frame is only the odometry reference */
    CHECK_EQ(h.odom_total_l, 0);
    CHECK_EQ(h.odom_total_r, 0);
}

static void test_link_timeout(void)
{
    hover_link_t h;
    hover_link_init(&h, 200);
    hover_link_tick(&h, 0);
    CHECK(!h.link_ok);                       /* nothing ever received */

    uint8_t p[TM_HOVER_FB_LEN];
    make_fb(p, 0, 0, 0, 0, 0, 0, 0);
    feed_frame(&h, p, sizeof p, 1000);
    hover_link_tick(&h, 1199);
    CHECK(h.link_ok);
    hover_link_tick(&h, 1200);
    CHECK(!h.link_ok);

    /* fresh frame revives it */
    feed_frame(&h, p, sizeof p, 1300);
    hover_link_tick(&h, 1310);
    CHECK(h.link_ok);

    /* survives a 32-bit tick rollover */
    feed_frame(&h, p, sizeof p, 0xFFFFFFF0u);
    hover_link_tick(&h, 0x00000010u);
    CHECK(h.link_ok);
}

static void test_odometry_unwrap(void)
{
    hover_link_t h;
    hover_link_init(&h, 200);
    uint8_t p[TM_HOVER_FB_LEN];

    make_fb(p, 0, 0, 0, 8990, 10, 0, 0);
    feed_frame(&h, p, sizeof p, 0);
    /* left goes forward across the wrap, right goes backward across it */
    make_fb(p, 0, 0, 0, 5, 8995, 0, 0);
    feed_frame(&h, p, sizeof p, 20);
    CHECK_EQ(h.odom_total_l, 15);
    CHECK_EQ(h.odom_total_r, -15);

    make_fb(p, 0, 0, 0, 305, 8795, 0, 0);
    feed_frame(&h, p, sizeof p, 40);
    CHECK_EQ(h.odom_total_l, 315);
    CHECK_EQ(h.odom_total_r, -215);

    /* out-of-range counter is rejected and leaves totals alone */
    make_fb(p, 0, 0, 0, 9000, 0, 0, 0);
    feed_frame(&h, p, sizeof p, 60);
    CHECK_EQ(h.odom_total_l, 315);
    CHECK_EQ(h.bad_count, 1);
}

static void test_rejects_foreign_frames(void)
{
    hover_link_t h;
    hover_link_init(&h, 200);

    /* valid frame, wrong opcode (a ground-link TM_STATE on the wrong wire) */
    uint8_t p[TM_HOVER_FB_LEN];
    make_fb(p, 0, 0, 0, 0, 0, 0, 0);
    p[0] = TM_STATE;
    CHECK_EQ(feed_frame(&h, p, sizeof p, 0), 0);
    CHECK_EQ(h.bad_count, 1);

    /* right opcode, wrong length */
    make_fb(p, 0, 0, 0, 0, 0, 0, 0);
    CHECK_EQ(feed_frame(&h, p, sizeof p - 1, 0), 0);
    CHECK_EQ(h.bad_count, 2);
    CHECK(!h.link_ok);

    /* corrupted byte -> CRC failure, then the decoder resyncs on the next frame */
    uint8_t frame[FRAME_MAX_SIZE];
    size_t n = frame_encode(frame, sizeof frame, p, sizeof p);
    frame[7] ^= 0x55;
    for (size_t i = 0; i < n; i++) {
        hover_link_feed(&h, frame[i], 0);
    }
    CHECK(!h.link_ok);
    CHECK_EQ(feed_frame(&h, p, sizeof p, 0), 1);
    CHECK(h.link_ok);
}

static void test_publish(void)
{
    hover_link_t h;
    hover_link_init(&h, 200);
    uint8_t buf[64];
    tlm_writer_t w;

    /* link down before any feedback: everything zero, 19 bytes */
    tlm_writer_init(&w, buf, sizeof buf);
    hover_link_publish(&h, &w);
    CHECK_EQ(w.len, 19);
    CHECK_EQ(buf[0], 0);

    uint8_t p[TM_HOVER_FB_LEN];
    make_fb(p, HOVER_FB_F_ENABLED | HOVER_FB_F_FAULT_R, 300, 301, 0, 0, 3600, 250);
    p[3] = 2; /* err_r */
    feed_frame(&h, p, sizeof p, 0);
    make_fb(p, HOVER_FB_F_ENABLED | HOVER_FB_F_FAULT_R, 300, 301, 900, 450, 3600, 250);
    p[3] = 2;
    feed_frame(&h, p, sizeof p, 20);

    tlm_writer_init(&w, buf, sizeof buf);
    hover_link_publish(&h, &w);
    CHECK_EQ(w.len, 19);
    CHECK_EQ(buf[0], 1);
    CHECK_EQ(buf[1], HOVER_FB_F_ENABLED | HOVER_FB_F_FAULT_R);
    CHECK_EQ(buf[2], 0x20);
    CHECK_EQ((int16_t)(buf[3] | (buf[4] << 8)), 300);
    CHECK_EQ((int16_t)(buf[5] | (buf[6] << 8)), 301);
    CHECK_EQ((int32_t)(buf[7] | (buf[8] << 8) | (buf[9] << 16) | ((uint32_t)buf[10] << 24)), 900);
    CHECK_EQ((int32_t)(buf[11] | (buf[12] << 8) | (buf[13] << 16) | ((uint32_t)buf[14] << 24)), 450);
    CHECK_EQ((uint16_t)(buf[15] | (buf[16] << 8)), 3600);
    CHECK_EQ((int16_t)(buf[17] | (buf[18] << 8)), 250);

    /* link drops: live fields zero, odometry kept */
    hover_link_tick(&h, 1000);
    tlm_writer_init(&w, buf, sizeof buf);
    hover_link_publish(&h, &w);
    CHECK_EQ(buf[0], 0);
    CHECK_EQ(buf[1], 0);
    CHECK_EQ((int16_t)(buf[3] | (buf[4] << 8)), 0);
    CHECK_EQ((int32_t)(buf[7] | (buf[8] << 8) | (buf[9] << 16) | ((uint32_t)buf[10] << 24)), 900);
}

static void run_tests(void)
{
    test_encode_drive();
    test_decode_feedback();
    test_link_timeout();
    test_odometry_unwrap();
    test_rejects_foreign_frames();
    test_publish();
}

TEST_MAIN()
