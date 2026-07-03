#include "rover_core/uplink.h"

#include "rover_core/command.h"
#include "rover_core/status.h"

void uplink_init(uplink_t *u, registry_t *reg)
{
    frame_decoder_init(&u->dec);
    u->reg = reg;
    u->last_status = ROVER_OK;
    u->have_status = false;
}

void uplink_feed(uplink_t *u, uint8_t b, uint32_t now_ms)
{
    const uint8_t *payload;
    size_t len;

    if (!frame_decoder_push(&u->dec, b, &payload, &len)) {
        return;  /* mid-frame or framing error (decoder handles resync) */
    }

    command_t cmd;
    if (!command_decode(payload, len, &cmd)) {
        /* a valid frame with an empty payload: nothing to execute */
        u->last_status = ROVER_ERR_ARGS;
        u->have_status = true;
        return;
    }

    u->last_status = registry_dispatch(u->reg, &cmd, now_ms);
    u->have_status = true;
}

void uplink_pump(uplink_t *u, const link_t *link, uint32_t now_ms)
{
    int b;
    while ((b = link_read_byte(link)) >= 0) {
        uplink_feed(u, (uint8_t)b, now_ms);
    }
}
