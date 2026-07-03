#include "rover_core/telemetry.h"

#include "rover_core/protocol.h"

void tlm_writer_init(tlm_writer_t *w, uint8_t *buf, size_t cap)
{
    w->buf = buf;
    w->cap = cap;
    w->len = 0;
    w->overflow = false;
}

static void put_byte(tlm_writer_t *w, uint8_t b)
{
    if (w->len < w->cap) {
        w->buf[w->len++] = b;
    } else {
        w->overflow = true;
    }
}

void tlm_put_u8(tlm_writer_t *w, uint8_t value)
{
    put_byte(w, value);
}

void tlm_put_i8(tlm_writer_t *w, int8_t value)
{
    put_byte(w, (uint8_t)value);
}

void tlm_put_u16(tlm_writer_t *w, uint16_t value)
{
    put_byte(w, (uint8_t)(value & 0xFF));
    put_byte(w, (uint8_t)((value >> 8) & 0xFF));
}

void tlm_put_i16(tlm_writer_t *w, int16_t value)
{
    tlm_put_u16(w, (uint16_t)value);
}

void tlm_put_u32(tlm_writer_t *w, uint32_t value)
{
    put_byte(w, (uint8_t)(value & 0xFF));
    put_byte(w, (uint8_t)((value >> 8) & 0xFF));
    put_byte(w, (uint8_t)((value >> 16) & 0xFF));
    put_byte(w, (uint8_t)((value >> 24) & 0xFF));
}

void tlm_put_i32(tlm_writer_t *w, int32_t value)
{
    tlm_put_u32(w, (uint32_t)value);
}

void tlm_put_throttle(tlm_writer_t *w, float value)
{
    if (value > 1.0f) {
        value = 1.0f;
    } else if (value < -1.0f) {
        value = -1.0f;
    }
    /* round to nearest milli-unit */
    float scaled = value * (float)THROTTLE_SCALE;
    int16_t milli = (int16_t)(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
    tlm_put_i16(w, milli);
}
