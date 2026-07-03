#include "check.h"
#include "rover_core/command.h"
#include "rover_core/protocol.h"

static void run_tests(void)
{
    /* SET_THROTTLE 500, -300 : opcode + i16 LE + i16 LE */
    const uint8_t payload[] = {TC_SET_THROTTLE, 0xF4, 0x01, 0xD4, 0xFE};
    command_t cmd;
    CHECK(command_decode(payload, sizeof payload, &cmd));
    CHECK_EQ(cmd.opcode, TC_SET_THROTTLE);
    CHECK_EQ(cmd.len, 4);

    int16_t l = 0, r = 0;
    CHECK(command_read_i16(&cmd, 0, &l));
    CHECK(command_read_i16(&cmd, 2, &r));
    CHECK_EQ(l, 500);
    CHECK_EQ(r, -300);

    /* u8 reads and bounds checks */
    uint8_t b = 0;
    CHECK(command_read_u8(&cmd, 0, &b));
    CHECK_EQ(b, 0xF4);
    CHECK(command_read_u8(&cmd, 3, &b));
    CHECK_EQ(b, 0xFE);
    CHECK(!command_read_u8(&cmd, 4, &b));      /* just past the end */
    CHECK(!command_read_i16(&cmd, 3, &l));     /* would read one byte too far */

    /* single-opcode command (e.g. TC_ARM 1) */
    const uint8_t arm[] = {TC_ARM, 0x01};
    CHECK(command_decode(arm, sizeof arm, &cmd));
    CHECK_EQ(cmd.opcode, TC_ARM);
    CHECK_EQ(cmd.len, 1);
    CHECK(command_read_u8(&cmd, 0, &b));
    CHECK_EQ(b, 1);

    /* empty payload cannot be decoded */
    CHECK(!command_decode(payload, 0, &cmd));

    /* u32 little-endian */
    const uint8_t p32[] = {0x99, 0x78, 0x56, 0x34, 0x12};
    CHECK(command_decode(p32, sizeof p32, &cmd));
    uint32_t v = 0;
    CHECK(command_read_u32(&cmd, 0, &v));
    CHECK_EQ(v, 0x12345678u);
}

TEST_MAIN()
