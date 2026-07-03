#ifndef ROVER_CORE_LINK_H
#define ROVER_CORE_LINK_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/**
 * Abstract byte transport (the "link").
 *
 * The core never talks to a concrete UART: it only sees this vtable. On the
 * target it is backed by USART1 (to the ESP32 bridge, or a USB-TTL adapter
 * during development). In the host unit tests it is backed by in-memory
 * buffers. A native USB-CDC backend can be added later without touching any
 * core code.
 */
typedef struct link_s {
    void *ctx;
    /* Write `len` bytes. Implementations may block; keep payloads small. */
    void (*write)(void *ctx, const uint8_t *data, size_t len);
    /* Return the next received byte (0..255), or -1 if none is available. */
    int  (*read_byte)(void *ctx);
} link_t;

static inline void link_write(const link_t *l, const uint8_t *data, size_t len)
{
    l->write(l->ctx, data, len);
}

static inline void link_write_str(const link_t *l, const char *s)
{
    l->write(l->ctx, (const uint8_t *)s, strlen(s));
}

static inline int link_read_byte(const link_t *l)
{
    return l->read_byte(l->ctx);
}

#endif /* ROVER_CORE_LINK_H */
