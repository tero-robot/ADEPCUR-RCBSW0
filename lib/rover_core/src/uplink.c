#include "rover_core/uplink.h"

#include "rover_core/command.h"
#include "rover_core/status.h"

void uplink_init(uplink_t *u, registry_t *reg)
{
    for (unsigned p = 0; p < UPLINK_PORTS; p++) {
        frame_decoder_init(&u->dec[p]);
        u->allow[p] = NULL;
    }
    u->reg = reg;
    u->last_status = ROVER_OK;
    u->have_status = false;
}

void uplink_set_filter(uplink_t *u, unsigned port, uplink_filter_fn allow)
{
    if (port < UPLINK_PORTS) {
        u->allow[port] = allow;
    }
}

void uplink_feed_port(uplink_t *u, unsigned port, uint8_t b, uint32_t now_ms)
{
    const uint8_t *payload;
    size_t len;

    if (port >= UPLINK_PORTS) {
        return;
    }
    if (!frame_decoder_push(&u->dec[port], b, &payload, &len)) {
        return;  /* mid-frame or framing error (decoder handles resync) */
    }

    command_t cmd;
    if (!command_decode(payload, len, &cmd)) {
        /* a valid frame with an empty payload: nothing to execute */
        u->last_status = ROVER_ERR_ARGS;
        u->have_status = true;
        return;
    }

    if (u->allow[port] != NULL && !u->allow[port](cmd.opcode)) {
        u->last_status = ROVER_ERR_UNKNOWN_CMD;  /* not available on this link */
        u->have_status = true;
        return;
    }

    u->last_status = registry_dispatch(u->reg, &cmd, now_ms);
    u->have_status = true;
}

void uplink_feed(uplink_t *u, uint8_t b, uint32_t now_ms)
{
    uplink_feed_port(u, 0, b, now_ms);
}

void uplink_pump(uplink_t *u, const link_t *link, uint32_t now_ms)
{
    int b;
    while ((b = link_read_byte(link)) >= 0) {
        uplink_feed(u, (uint8_t)b, now_ms);
    }
}
