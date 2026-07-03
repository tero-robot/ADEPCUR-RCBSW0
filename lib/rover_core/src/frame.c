#include "rover_core/frame.h"

#include "rover_core/crc8.h"

size_t frame_encode(uint8_t *out, size_t out_cap, const uint8_t *payload, size_t len)
{
    if (len == 0 || len > FRAME_PAYLOAD_MAX) {
        return 0;
    }
    const size_t total = FRAME_HEADER_SIZE + len + FRAME_TRAILER_SIZE;
    if (out_cap < total) {
        return 0;
    }

    size_t i = 0;
    out[i++] = FRAME_SYNC0;
    out[i++] = FRAME_SYNC1;
    out[i++] = (uint8_t)len;
    for (size_t j = 0; j < len; j++) {
        out[i++] = payload[j];
    }
    out[i++] = crc8(payload, len);
    out[i++] = FRAME_TERMINATOR;
    return total;
}

void frame_decoder_init(frame_decoder_t *d)
{
    d->state = FRAME_DEC_IDLE;
    d->len = 0;
    d->idx = 0;
    d->crc_calc = 0;
    d->last_error = FRAME_ERR_NONE;
    d->frames_ok = 0;
    d->error_count = 0;
}

/* Record an error and drop back to hunting for a fresh sync sequence. */
static void fail(frame_decoder_t *d, frame_err_t err)
{
    d->last_error = err;
    d->error_count++;
    d->state = FRAME_DEC_IDLE;
}

bool frame_decoder_push(frame_decoder_t *d, uint8_t b,
                        const uint8_t **out_payload, size_t *out_len)
{
    switch (d->state) {
    case FRAME_DEC_IDLE:
        if (b == FRAME_SYNC0) {
            d->state = FRAME_DEC_SYNC1;
        }
        /* any other byte: keep hunting for SYNC0, silently */
        break;

    case FRAME_DEC_SYNC1:
        if (b == FRAME_SYNC1) {
            d->state = FRAME_DEC_LEN;
        } else if (b == FRAME_SYNC0) {
            /* stay armed on a repeated SYNC0 (e.g. 0x40 0x40 0x3C) */
        } else {
            fail(d, FRAME_ERR_BAD_SYNC);
        }
        break;

    case FRAME_DEC_LEN:
        if (b == 0) {
            fail(d, FRAME_ERR_BAD_LEN);
        } else {
            d->len = b;                 /* 1..255, always fits the buffer */
            d->idx = 0;
            d->state = FRAME_DEC_PAYLOAD;
        }
        break;

    case FRAME_DEC_PAYLOAD:
        d->payload[d->idx++] = b;
        if (d->idx >= d->len) {
            d->crc_calc = crc8(d->payload, d->len);
            d->state = FRAME_DEC_CRC;
        }
        break;

    case FRAME_DEC_CRC:
        if (b == d->crc_calc) {
            d->state = FRAME_DEC_TERM;
        } else {
            fail(d, FRAME_ERR_BAD_CRC);
        }
        break;

    case FRAME_DEC_TERM:
        if (b == FRAME_TERMINATOR) {
            d->state = FRAME_DEC_IDLE;
            d->frames_ok++;
            d->last_error = FRAME_ERR_NONE;
            *out_payload = d->payload;
            *out_len = d->len;
            return true;
        }
        fail(d, FRAME_ERR_BAD_TERM);
        break;
    }

    return false;
}
