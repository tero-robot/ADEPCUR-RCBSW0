#include "check.h"
#include "rover_core/motion_control.h"
#include "rover_core/protocol.h"
#include "rover_core/status.h"

#include <math.h>
#include <string.h>

/* Build a command_t over a small stack payload. */
static command_t make_cmd(uint8_t *store, uint8_t opcode, const uint8_t *fields, size_t nfields)
{
    store[0] = opcode;
    if (nfields) {
        memcpy(store + 1, fields, nfields);
    }
    command_t c;
    command_decode(store, nfields + 1, &c);
    return c;
}

static command_t set_throttle(uint8_t *store, int16_t l, int16_t r)
{
    uint8_t f[4] = {
        (uint8_t)(l & 0xFF), (uint8_t)((l >> 8) & 0xFF),
        (uint8_t)(r & 0xFF), (uint8_t)((r >> 8) & 0xFF),
    };
    return make_cmd(store, TC_SET_THROTTLE, f, sizeof f);
}

static command_t arm(uint8_t *store, uint8_t state)
{
    return make_cmd(store, TC_ARM, &state, 1);
}

static int approx(float a, float b) { return fabsf(a - b) < 1e-4f; }

static void run_tests(void)
{
    motion_control_t m;
    uint8_t s[8];

    /* Starts disarmed; throttle commands are refused and outputs are zero. */
    motion_control_init(&m, 0);
    command_t c = set_throttle(s, 500, -500);
    CHECK_EQ(motion_control_on_command(&m, &c, 0), ROVER_ERR_NOT_ARMED);
    CHECK(approx(motion_control_output_l(&m), 0.0f));

    /* Arm, then set throttle. */
    c = arm(s, 1);
    CHECK_EQ(motion_control_on_command(&m, &c, 0), ROVER_OK);
    c = set_throttle(s, 500, -300);
    CHECK_EQ(motion_control_on_command(&m, &c, 10), ROVER_OK);
    CHECK(approx(motion_control_output_l(&m), 0.5f));
    CHECK(approx(motion_control_output_r(&m), -0.3f));

    /* Disarm zeroes the outputs and clears stored throttle. */
    c = arm(s, 0);
    CHECK_EQ(motion_control_on_command(&m, &c, 20), ROVER_OK);
    CHECK(approx(motion_control_output_l(&m), 0.0f));
    CHECK(approx(motion_control_output_r(&m), 0.0f));

    /* Range and argument validation. */
    c = arm(s, 1);
    motion_control_on_command(&m, &c, 0);
    c = set_throttle(s, THROTTLE_SCALE + 1, 0);
    CHECK_EQ(motion_control_on_command(&m, &c, 0), ROVER_ERR_RANGE);
    c = set_throttle(s, 0, -(THROTTLE_SCALE + 1));
    CHECK_EQ(motion_control_on_command(&m, &c, 0), ROVER_ERR_RANGE);

    /* Truncated SET_THROTTLE payload -> ARGS. */
    c = make_cmd(s, TC_SET_THROTTLE, (const uint8_t[]){0x01, 0x00}, 2);
    CHECK_EQ(motion_control_on_command(&m, &c, 0), ROVER_ERR_ARGS);

    /* ARM with no state byte -> ARGS. */
    c = make_cmd(s, TC_ARM, NULL, 0);
    CHECK_EQ(motion_control_on_command(&m, &c, 0), ROVER_ERR_ARGS);

    /* Unknown opcode is not ours. */
    c = make_cmd(s, 0x7E, NULL, 0);
    CHECK_EQ(motion_control_on_command(&m, &c, 0), ROVER_NOT_HANDLED);

    /* Comms-loss failsafe: coast after 1000 ms with no fresh command. */
    motion_control_init(&m, 1000);
    c = arm(s, 1);
    motion_control_on_command(&m, &c, 0);
    c = set_throttle(s, 800, 800);
    motion_control_on_command(&m, &c, 0);

    motion_control_tick(&m, 500);
    CHECK(approx(motion_control_output_l(&m), 0.8f)); /* still driving */
    CHECK(!m.failsafe_active);

    motion_control_tick(&m, 1000);
    CHECK(approx(motion_control_output_l(&m), 0.0f)); /* failsafe engaged */
    CHECK(m.failsafe_active);
    CHECK(m.armed);                                   /* stays armed */

    /* A fresh command clears the failsafe and resumes driving. */
    c = set_throttle(s, 600, 600);
    motion_control_on_command(&m, &c, 1000);
    CHECK(!m.failsafe_active);
    CHECK(approx(motion_control_output_l(&m), 0.6f));
}

TEST_MAIN()
