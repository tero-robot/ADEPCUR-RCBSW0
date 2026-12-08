#include "rover_core/uplink.h"

#include "rover_core/command.h"
#include "rover_core/protocol.h"
#include "rover_core/status.h"

void uplink_init(uplink_t *u, registry_t *reg)
{
    for (unsigned p = 0; p < UPLINK_PORTS; p++) {
        frame_decoder_init(&u->dec[p]);
        u->allow[p] = NULL;
    }
    u->master = UPLINK_PORTS;
    u->master_hold_ms = 0;
    u->master_last_ms = 0;
    u->master_seen = false;
    u->mask_on = false;
    u->mask_ms = 0;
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

void uplink_set_master(uplink_t *u, unsigned port, uint32_t hold_ms)
{
    u->master = port < UPLINK_PORTS ? port : UPLINK_PORTS;
    u->master_hold_ms = hold_ms;
    u->master_seen = false;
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

    if (cmd.opcode == TC_LINK_MASK) {
        uint8_t on;
        if (u->master >= UPLINK_PORTS || port != u->master) {
            u->last_status = ROVER_ERR_UNKNOWN_CMD;
        } else if (!command_read_u8(&cmd, 0, &on)) {
            u->last_status = ROVER_ERR_ARGS;
        } else {
            u->mask_on = on != 0;
            u->mask_ms = now_ms;
            u->last_status = ROVER_OK;
        }
        u->have_status = true;
        return;
    }
    if (u->mask_on && (uint32_t)(now_ms - u->mask_ms) >= UPLINK_MASK_HOLD_MS) {
        u->mask_on = false;  /* the master stopped repeating it */
    }

    if (u->master < UPLINK_PORTS && (cmd.opcode == TC_ARM || cmd.opcode == TC_SET_THROTTLE)) {
        if (port == u->master) {
            u->master_last_ms = now_ms;
            u->master_seen = true;
        } else if (u->mask_on ||
                   (u->master_seen && (uint32_t)(now_ms - u->master_last_ms) < u->master_hold_ms)) {
            uint8_t arm = 1;
            const bool disarm = cmd.opcode == TC_ARM && command_read_u8(&cmd, 0, &arm) && arm == 0;
            if (!disarm) {
                return;  /* the master is driving: this port is masked */
            }
        }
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
