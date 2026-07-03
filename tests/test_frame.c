#include "check.h"
#include "rover_core/crc8.h"
#include "rover_core/frame.h"

#include <string.h>

/* Feed a whole buffer through the decoder; return the count of complete frames
 * and copy the last decoded payload out (if any). */
static int feed(frame_decoder_t *d, const uint8_t *buf, size_t n,
                uint8_t *last_payload, size_t *last_len)
{
    int frames = 0;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *pl;
        size_t len;
        if (frame_decoder_push(d, buf[i], &pl, &len)) {
            frames++;
            if (last_payload) {
                memcpy(last_payload, pl, len);
            }
            if (last_len) {
                *last_len = len;
            }
        }
    }
    return frames;
}

static void run_tests(void)
{
    uint8_t frame[FRAME_MAX_SIZE];
    const uint8_t payload[] = {0x03, 0xF4, 0x01, 0x0C, 0xFF}; /* opcode + 4 */

    /* ---- Encoding ---- */
    size_t n = frame_encode(frame, sizeof frame, payload, sizeof payload);
    CHECK_EQ(n, FRAME_HEADER_SIZE + sizeof payload + FRAME_TRAILER_SIZE);
    CHECK_EQ(frame[0], FRAME_SYNC0);
    CHECK_EQ(frame[1], FRAME_SYNC1);
    CHECK_EQ(frame[2], sizeof payload);
    CHECK_EQ(memcmp(&frame[3], payload, sizeof payload), 0);
    CHECK_EQ(frame[3 + sizeof payload], crc8(payload, sizeof payload));
    CHECK_EQ(frame[n - 1], FRAME_TERMINATOR);

    /* Encoder rejects invalid lengths / small buffers. */
    CHECK_EQ(frame_encode(frame, sizeof frame, payload, 0), 0);
    CHECK_EQ(frame_encode(frame, sizeof frame, payload, FRAME_PAYLOAD_MAX + 1), 0);
    CHECK_EQ(frame_encode(frame, 4, payload, sizeof payload), 0);

    /* ---- Happy-path decode ---- */
    frame_decoder_t d;
    frame_decoder_init(&d);
    uint8_t out[FRAME_PAYLOAD_BUF];
    size_t out_len = 0;
    CHECK_EQ(feed(&d, frame, n, out, &out_len), 1);
    CHECK_EQ(out_len, sizeof payload);
    CHECK_EQ(memcmp(out, payload, sizeof payload), 0);
    CHECK_EQ(d.frames_ok, 1);
    CHECK_EQ(d.error_count, 0);

    /* ---- Resync after leading garbage ---- */
    frame_decoder_init(&d);
    uint8_t garbage[] = {0x00, 0xFF, 0x40, 0x11, 0x22};
    feed(&d, garbage, sizeof garbage, NULL, NULL);
    CHECK_EQ(feed(&d, frame, n, out, &out_len), 1);

    /* ---- Repeated SYNC0 before SYNC1 still decodes ---- */
    frame_decoder_init(&d);
    uint8_t pre[] = {FRAME_SYNC0, FRAME_SYNC0};
    feed(&d, pre, sizeof pre, NULL, NULL);
    /* drop the first SYNC0 of the real frame since we already sent two */
    CHECK_EQ(feed(&d, frame + 1, n - 1, out, &out_len), 1);

    /* ---- Bad CRC is rejected, decoder recovers on the next frame ---- */
    frame_decoder_init(&d);
    uint8_t bad = frame[3 + sizeof payload] ^ 0xFF;
    uint8_t corrupt[FRAME_MAX_SIZE];
    memcpy(corrupt, frame, n);
    corrupt[3 + sizeof payload] = bad;
    CHECK_EQ(feed(&d, corrupt, n, NULL, NULL), 0);
    CHECK_EQ(d.last_error, FRAME_ERR_BAD_CRC);
    CHECK_EQ(feed(&d, frame, n, NULL, NULL), 1); /* recovered */

    /* ---- Bad terminator ---- */
    frame_decoder_init(&d);
    memcpy(corrupt, frame, n);
    corrupt[n - 1] = 0x00;
    CHECK_EQ(feed(&d, corrupt, n, NULL, NULL), 0);
    CHECK_EQ(d.last_error, FRAME_ERR_BAD_TERM);

    /* ---- Zero length is rejected ---- */
    frame_decoder_init(&d);
    uint8_t zerolen[] = {FRAME_SYNC0, FRAME_SYNC1, 0x00};
    feed(&d, zerolen, sizeof zerolen, NULL, NULL);
    CHECK_EQ(d.last_error, FRAME_ERR_BAD_LEN);

    /* ---- Two back-to-back frames both decode ---- */
    frame_decoder_init(&d);
    uint8_t two[2 * FRAME_MAX_SIZE];
    memcpy(two, frame, n);
    memcpy(two + n, frame, n);
    CHECK_EQ(feed(&d, two, 2 * n, NULL, NULL), 2);
    CHECK_EQ(d.frames_ok, 2);
}

TEST_MAIN()
