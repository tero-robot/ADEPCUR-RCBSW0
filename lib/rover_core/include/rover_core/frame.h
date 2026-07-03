#ifndef ROVER_CORE_FRAME_H
#define ROVER_CORE_FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * `simpleprotocol` framing (wire-compatible with nhorro/simpleprotocol).
 *
 *   +-------+-------+-------+--------------+-------+------------+
 *   | SYNC0 | SYNC1 |  LEN  |   PAYLOAD    | CRC8  | TERMINATOR |
 *   | 0x40  | 0x3C  |  1B   |  LEN bytes   |  1B   |   0x0A     |
 *   +-------+-------+-------+--------------+-------+------------+
 *
 * LEN is the payload length (1..255). CRC8 covers the PAYLOAD only.
 */
#define FRAME_SYNC0        0x40  /* '@' */
#define FRAME_SYNC1        0x3C  /* '<' */
#define FRAME_TERMINATOR   0x0A  /* '\n' */

#define FRAME_PAYLOAD_MAX  255                 /* max value of the LEN byte  */
#define FRAME_PAYLOAD_BUF  256                 /* decoder payload buffer     */
#define FRAME_HEADER_SIZE  3                   /* sync0 + sync1 + len        */
#define FRAME_TRAILER_SIZE 2                   /* crc8 + terminator          */
#define FRAME_MAX_SIZE     (FRAME_HEADER_SIZE + FRAME_PAYLOAD_MAX + FRAME_TRAILER_SIZE)

/* ---- Encoder ----------------------------------------------------------- */

/**
 * Encode `payload` (length 1..255) into a complete frame in `out`.
 * Returns the total frame length, or 0 if the arguments are invalid or `out`
 * is too small (need FRAME_HEADER_SIZE + len + FRAME_TRAILER_SIZE bytes).
 */
size_t frame_encode(uint8_t *out, size_t out_cap, const uint8_t *payload, size_t len);

/* ---- Streaming decoder ------------------------------------------------- */

typedef enum {
    FRAME_DEC_IDLE = 0,   /* waiting for SYNC0                */
    FRAME_DEC_SYNC1,      /* got SYNC0, waiting for SYNC1     */
    FRAME_DEC_LEN,        /* waiting for the length byte      */
    FRAME_DEC_PAYLOAD,    /* collecting payload bytes         */
    FRAME_DEC_CRC,        /* waiting for the CRC8 byte        */
    FRAME_DEC_TERM        /* waiting for the terminator       */
} frame_dec_state_t;

typedef enum {
    FRAME_ERR_NONE = 0,
    FRAME_ERR_BAD_SYNC,
    FRAME_ERR_BAD_LEN,
    FRAME_ERR_BAD_CRC,
    FRAME_ERR_BAD_TERM
} frame_err_t;

typedef struct {
    frame_dec_state_t state;
    uint8_t  payload[FRAME_PAYLOAD_BUF];
    uint16_t len;        /* declared payload length            */
    uint16_t idx;        /* payload bytes received so far       */
    uint8_t  crc_calc;   /* CRC computed once payload complete  */

    /* diagnostics (published/inspectable, never block the FSM) */
    frame_err_t last_error;
    uint32_t    frames_ok;
    uint32_t    error_count;
} frame_decoder_t;

void frame_decoder_init(frame_decoder_t *d);

/**
 * Feed one received byte into the decoder.
 *
 * Returns true exactly when a complete, CRC-valid, correctly terminated frame
 * has just been assembled: `*out_payload` then points at d->payload and
 * `*out_len` holds its length. Returns false otherwise (mid-frame, or on a
 * framing error, after which the decoder resyncs from FRAME_DEC_IDLE).
 */
bool frame_decoder_push(frame_decoder_t *d, uint8_t b,
                        const uint8_t **out_payload, size_t *out_len);

#endif /* ROVER_CORE_FRAME_H */
