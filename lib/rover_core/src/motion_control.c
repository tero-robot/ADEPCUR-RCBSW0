#include "rover_core/motion_control.h"

#include "rover_core/protocol.h"
#include "rover_core/status.h"

void motion_control_init(motion_control_t *m, uint32_t failsafe_ms)
{
    m->armed = false;
    m->throttle_l = 0.0f;
    m->throttle_r = 0.0f;
    m->last_cmd_ms = 0;
    m->failsafe_ms = failsafe_ms;
    m->failsafe_active = false;
}

static void stop(motion_control_t *m)
{
    m->throttle_l = 0.0f;
    m->throttle_r = 0.0f;
}

int motion_control_on_command(motion_control_t *m, const command_t *cmd, uint32_t now_ms)
{
    switch (cmd->opcode) {
    case TC_ARM: {
        uint8_t state;
        if (!command_read_u8(cmd, 0, &state)) {
            return ROVER_ERR_ARGS;
        }
        m->armed = (state != 0);
        if (!m->armed) {
            stop(m);
            m->failsafe_active = false;
        }
        return ROVER_OK;
    }

    case TC_SET_THROTTLE: {
        if (!m->armed) {
            return ROVER_ERR_NOT_ARMED;
        }
        int16_t l, r;
        if (!command_read_i16(cmd, 0, &l) || !command_read_i16(cmd, 2, &r)) {
            return ROVER_ERR_ARGS;
        }
        if (l < -THROTTLE_SCALE || l > THROTTLE_SCALE ||
            r < -THROTTLE_SCALE || r > THROTTLE_SCALE) {
            return ROVER_ERR_RANGE;
        }
        m->throttle_l = (float)l / (float)THROTTLE_SCALE;
        m->throttle_r = (float)r / (float)THROTTLE_SCALE;
        m->last_cmd_ms = now_ms;
        m->failsafe_active = false;
        return ROVER_OK;
    }

    default:
        return ROVER_NOT_HANDLED;
    }
}

void motion_control_tick(motion_control_t *m, uint32_t now_ms)
{
    if (!m->armed || m->failsafe_ms == 0) {
        return;
    }
    /* Comms-loss failsafe: if no throttle command has arrived recently, coast.
     * Stay armed so a fresh SET_THROTTLE resumes immediately. Unsigned wrap is
     * fine here: (now - last) stays correct across a 32-bit tick rollover. */
    if ((now_ms - m->last_cmd_ms) >= m->failsafe_ms) {
        if (m->throttle_l != 0.0f || m->throttle_r != 0.0f) {
            stop(m);
        }
        m->failsafe_active = true;
    }
}

void motion_control_publish(motion_control_t *m, tlm_writer_t *w)
{
    tlm_put_u8(w, m->armed ? 1u : 0u);
    tlm_put_u8(w, m->failsafe_active ? 1u : 0u);
    tlm_put_throttle(w, motion_control_output_l(m));
    tlm_put_throttle(w, motion_control_output_r(m));
}

float motion_control_output_l(const motion_control_t *m)
{
    return m->armed ? m->throttle_l : 0.0f;
}

float motion_control_output_r(const motion_control_t *m)
{
    return m->armed ? m->throttle_r : 0.0f;
}
