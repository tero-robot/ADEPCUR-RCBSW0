#include "app/sys_service.h"

#include "board/board.h"
#include "drivers/led.h"
#include "rover_core/command.h"
#include "rover_core/protocol.h"
#include "rover_core/status.h"

typedef struct {
    uint8_t led;
} sys_state_t;

static sys_state_t s_state;

static void sys_init(service_t *self)
{
    (void)self;
    s_state.led = 0;
    /* Leave the LED in its default HEARTBEAT mode so it blinks until a TC_LED
     * command explicitly forces it on/off. */
}

static int sys_on_command(service_t *self, const command_t *cmd, uint32_t now_ms)
{
    (void)self;
    (void)now_ms;
    if (cmd->opcode == TC_BOOT_ENTER) {
        uint32_t key;
        if (!command_read_u32(cmd, 0, &key)) {
            return ROVER_ERR_ARGS;
        }
        if (key != BOOT_ENTER_KEY) {
            return ROVER_ERR_RANGE;
        }
#ifdef USE_BOOTLOADER
        board_enter_bootloader();   /* never returns: motors stop with the reset */
#else
        return ROVER_ERR_UNKNOWN_CMD; /* no bootloader behind this build */
#endif
    }
    if (cmd->opcode != TC_LED) {
        return ROVER_NOT_HANDLED;
    }
    uint8_t state;
    if (!command_read_u8(cmd, 0, &state)) {
        return ROVER_ERR_ARGS;
    }
    s_state.led = state ? 1u : 0u;
    /* Override the heartbeat: force the LED solid to match the command. */
    led_set_mode(s_state.led ? LED_MODE_ON : LED_MODE_OFF);
    return ROVER_OK;
}

static void sys_publish(service_t *self, tlm_writer_t *w)
{
    (void)self;
    tlm_put_u8(w, s_state.led);
}

service_t *sys_service(void)
{
    static const service_vtable_t vt = {
        .init = sys_init,
        .tick = NULL,
        .on_command = sys_on_command,
        .publish = sys_publish,
    };
    static service_t svc = {.name = "sys", .vt = &vt, .state = &s_state};
    return &svc;
}
