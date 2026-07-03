#include "check.h"
#include "rover_core/protocol.h"
#include "rover_core/telemetry.h"

static void run_tests(void)
{
    uint8_t buf[32];
    tlm_writer_t w;

    /* Little-endian layout for each width. */
    tlm_writer_init(&w, buf, sizeof buf);
    tlm_put_u8(&w, 0xAB);
    tlm_put_u16(&w, 0x1234);
    tlm_put_u32(&w, 0x89ABCDEFu);
    tlm_put_i16(&w, -2);
    CHECK_EQ(w.len, 1 + 2 + 4 + 2);
    CHECK_EQ(buf[0], 0xAB);
    CHECK_EQ(buf[1], 0x34);
    CHECK_EQ(buf[2], 0x12);
    CHECK_EQ(buf[3], 0xEF);
    CHECK_EQ(buf[4], 0xCD);
    CHECK_EQ(buf[5], 0xAB);
    CHECK_EQ(buf[6], 0x89);
    CHECK_EQ(buf[7], 0xFE); /* -2 = 0xFFFE LE */
    CHECK_EQ(buf[8], 0xFF);
    CHECK(!w.overflow);

    /* Throttle scaling + rounding + clamping. */
    tlm_writer_init(&w, buf, sizeof buf);
    tlm_put_throttle(&w, 0.5f);    /* -> 500 */
    tlm_put_throttle(&w, -0.3f);   /* -> -300 */
    tlm_put_throttle(&w, 2.0f);    /* clamp -> 1000 */
    tlm_put_throttle(&w, -9.0f);   /* clamp -> -1000 */
    int16_t v0 = (int16_t)(buf[0] | (buf[1] << 8));
    int16_t v1 = (int16_t)(buf[2] | (buf[3] << 8));
    int16_t v2 = (int16_t)(buf[4] | (buf[5] << 8));
    int16_t v3 = (int16_t)(buf[6] | (buf[7] << 8));
    CHECK_EQ(v0, 500);
    CHECK_EQ(v1, -300);
    CHECK_EQ(v2, THROTTLE_SCALE);
    CHECK_EQ(v3, -THROTTLE_SCALE);

    /* Overflow is flagged and never writes past the buffer. */
    uint8_t small[3];
    tlm_writer_init(&w, small, sizeof small);
    tlm_put_u32(&w, 0xDEADBEEFu); /* needs 4, only 3 available */
    CHECK(w.overflow);
    CHECK(w.len <= sizeof small);
}

TEST_MAIN()
