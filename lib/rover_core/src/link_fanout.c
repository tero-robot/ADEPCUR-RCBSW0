#include "rover_core/link_fanout.h"

void link_fanout_init(link_fanout_t *f)
{
    f->count = 0;
}

bool link_fanout_add(link_fanout_t *f, const link_t *member)
{
    if (member == NULL || f->count >= LINK_FANOUT_MAX) {
        return false;
    }
    f->links[f->count++] = member;
    return true;
}

static void fanout_write(void *ctx, const uint8_t *data, size_t len)
{
    const link_fanout_t *f = ctx;
    for (size_t i = 0; i < f->count; i++) {
        link_write(f->links[i], data, len);
    }
}

static int fanout_read(void *ctx)
{
    (void)ctx;
    return -1;
}

link_t link_fanout_make(link_fanout_t *f)
{
    link_t l = {
        .ctx = f,
        .write = fanout_write,
        .read_byte = fanout_read,
    };
    return l;
}
