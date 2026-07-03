#include "app/motion_service.h"

#include "board/config.h"
#include "drivers/motor.h"
#include "rover_core/motion_control.h"

static motion_control_t s_motion;

static void motion_init(service_t *self)
{
    (void)self;
    motion_control_init(&s_motion, MOTION_FAILSAFE_MS);
    motor_coast();
}

static int motion_on_command(service_t *self, const command_t *cmd, uint32_t now_ms)
{
    (void)self;
    return motion_control_on_command(&s_motion, cmd, now_ms);
}

static void motion_tick(service_t *self, uint32_t now_ms)
{
    (void)self;
    motion_control_tick(&s_motion, now_ms);
    /* Push the (armed/failsafe-gated) outputs to the H-bridge every tick. */
    motor_set_left(motion_control_output_l(&s_motion));
    motor_set_right(motion_control_output_r(&s_motion));
}

static void motion_publish(service_t *self, tlm_writer_t *w)
{
    (void)self;
    motion_control_publish(&s_motion, w);
}

service_t *motion_service(void)
{
    static const service_vtable_t vt = {
        .init = motion_init,
        .tick = motion_tick,
        .on_command = motion_on_command,
        .publish = motion_publish,
    };
    static service_t svc = {.name = "motion", .vt = &vt, .state = &s_motion};
    return &svc;
}
