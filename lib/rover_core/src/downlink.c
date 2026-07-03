#include "rover_core/downlink.h"

#include "rover_core/protocol.h"
#include "rover_core/telemetry.h"

void downlink_init(downlink_t *d, registry_t *reg, uplink_t *up, const link_t *link)
{
    d->reg = reg;
    d->up = up;
    d->link = link;
}

void downlink_publish(downlink_t *d, uint32_t now_ms)
{
    tlm_writer_t w;
    tlm_writer_init(&w, d->payload, sizeof d->payload);

    /* Housekeeping fields (owned by the downlink itself). */
    tlm_put_u8(&w, TM_STATE);
    tlm_put_u32(&w, now_ms / 1000u);                 /* OBT, seconds */
    tlm_put_u8(&w, d->up->have_status ? (uint8_t)d->up->last_status
                                      : (uint8_t)TM_STATUS_NONE);

    /* Each service appends its own fields, in registration order. */
    registry_publish_all(d->reg, &w);

    size_t n = frame_encode(d->frame, sizeof d->frame, d->payload, w.len);
    if (n > 0) {
        link_write(d->link, d->frame, n);
    }
}
