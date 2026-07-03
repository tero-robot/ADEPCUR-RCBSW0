#include "check.h"
#include "rover_core/registry.h"
#include "rover_core/status.h"

#include <string.h>

/* Two fake services to exercise routing, fallthrough, tick and publish. */
typedef struct {
    int  tick_calls;
    int  handled;
    uint8_t tag;      /* opcode this service claims */
    uint8_t publish_byte;
} fake_state_t;

static void fake_tick(service_t *self, uint32_t now_ms)
{
    (void)now_ms;
    ((fake_state_t *)self->state)->tick_calls++;
}

static int fake_on_command(service_t *self, const command_t *cmd, uint32_t now_ms)
{
    (void)now_ms;
    fake_state_t *st = self->state;
    if (cmd->opcode == st->tag) {
        st->handled++;
        return ROVER_OK;
    }
    return ROVER_NOT_HANDLED;
}

static void fake_publish(service_t *self, tlm_writer_t *w)
{
    tlm_put_u8(w, ((fake_state_t *)self->state)->publish_byte);
}

static void run_tests(void)
{
    static const service_vtable_t vt = {
        .init = NULL,
        .tick = fake_tick,
        .on_command = fake_on_command,
        .publish = fake_publish,
    };

    fake_state_t sa = {.tag = 0x10, .publish_byte = 0xAA};
    fake_state_t sb = {.tag = 0x11, .publish_byte = 0xBB};
    service_t a = {.name = "a", .vt = &vt, .state = &sa};
    service_t b = {.name = "b", .vt = &vt, .state = &sb};
    service_t *items[] = {&a, &b};

    registry_t reg;
    registry_init(&reg, items, 2);

    /* Dispatch routes to the owning service. */
    command_t cmd = {.opcode = 0x11, .data = NULL, .len = 0};
    CHECK_EQ(registry_dispatch(&reg, &cmd, 0), ROVER_OK);
    CHECK_EQ(sb.handled, 1);
    CHECK_EQ(sa.handled, 0);

    /* Unknown opcode falls through everyone -> UNKNOWN_CMD. */
    cmd.opcode = 0x99;
    CHECK_EQ(registry_dispatch(&reg, &cmd, 0), ROVER_ERR_UNKNOWN_CMD);

    /* tick fans out to all services. */
    registry_tick_all(&reg, 123);
    CHECK_EQ(sa.tick_calls, 1);
    CHECK_EQ(sb.tick_calls, 1);

    /* publish concatenates in registration order. */
    uint8_t buf[8];
    tlm_writer_t w;
    tlm_writer_init(&w, buf, sizeof buf);
    registry_publish_all(&reg, &w);
    CHECK_EQ(w.len, 2);
    CHECK_EQ(buf[0], 0xAA);
    CHECK_EQ(buf[1], 0xBB);
}

TEST_MAIN()
