#include "rover_core/registry.h"

#include "rover_core/status.h"

void registry_init(registry_t *r, service_t **items, size_t count)
{
    r->items = items;
    r->count = count;
}

void registry_init_all(registry_t *r)
{
    for (size_t i = 0; i < r->count; i++) {
        service_t *s = r->items[i];
        if (s->vt->init) {
            s->vt->init(s);
        }
    }
}

void registry_tick_all(registry_t *r, uint32_t now_ms)
{
    for (size_t i = 0; i < r->count; i++) {
        service_t *s = r->items[i];
        if (s->vt->tick) {
            s->vt->tick(s, now_ms);
        }
    }
}

int registry_dispatch(registry_t *r, const command_t *cmd, uint32_t now_ms)
{
    for (size_t i = 0; i < r->count; i++) {
        service_t *s = r->items[i];
        if (!s->vt->on_command) {
            continue;
        }
        int status = s->vt->on_command(s, cmd, now_ms);
        if (status != ROVER_NOT_HANDLED) {
            return status;  /* first service to claim the command wins */
        }
    }
    return ROVER_ERR_UNKNOWN_CMD;
}

void registry_publish_all(registry_t *r, tlm_writer_t *w)
{
    for (size_t i = 0; i < r->count; i++) {
        service_t *s = r->items[i];
        if (s->vt->publish) {
            s->vt->publish(s, w);
        }
    }
}
