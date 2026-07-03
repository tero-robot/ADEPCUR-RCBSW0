#ifndef ROVER_CORE_TELEMETRY_H
#define ROVER_CORE_TELEMETRY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * Binary telemetry payload writer.
 *
 * A single tlm_writer_t is owned by the downlink publisher and passed to every
 * service in turn. Each service appends its own fields (little-endian) into the
 * shared payload buffer; the downlink then wraps the buffer in a frame. This
 * centralises telemetry arbitration: services never touch the UART, and the
 * on-wire field order is simply the service registration order (see the
 * TM_STATE layout in protocol.h).
 *
 * All writes are bounds checked; once the buffer is full, further writes are
 * dropped and `overflow` is set (so a misconfigured schema can't corrupt RAM).
 */
typedef struct {
    uint8_t *buf;
    size_t   cap;
    size_t   len;
    bool     overflow;
} tlm_writer_t;

void tlm_writer_init(tlm_writer_t *w, uint8_t *buf, size_t cap);

void tlm_put_u8 (tlm_writer_t *w, uint8_t  value);
void tlm_put_i8 (tlm_writer_t *w, int8_t   value);
void tlm_put_u16(tlm_writer_t *w, uint16_t value);
void tlm_put_i16(tlm_writer_t *w, int16_t  value);
void tlm_put_u32(tlm_writer_t *w, uint32_t value);
void tlm_put_i32(tlm_writer_t *w, int32_t  value);

/**
 * Append a throttle value: a float in [-1, 1] encoded as int16 milli-units
 * (THROTTLE_SCALE). Values outside the range are clamped.
 */
void tlm_put_throttle(tlm_writer_t *w, float value);

#endif /* ROVER_CORE_TELEMETRY_H */
