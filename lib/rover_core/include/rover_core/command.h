#ifndef ROVER_CORE_COMMAND_H
#define ROVER_CORE_COMMAND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * Decoded telecommand.
 *
 * A frame payload is split into an opcode (payload[0]) and the remaining field
 * bytes. `data` points into the caller's payload buffer, so it must stay valid
 * for as long as the command_t is used. Fields are little-endian; use the
 * bounds-checked readers below to pull them out.
 */
typedef struct {
    uint8_t        opcode;
    const uint8_t *data;   /* points just past the opcode */
    size_t         len;    /* number of field bytes (payload_len - 1) */
} command_t;

/** Split a frame payload into opcode + fields. False if payload is empty. */
bool command_decode(const uint8_t *payload, size_t payload_len, command_t *cmd);

/* Little-endian, bounds-checked field readers. Each returns false and leaves
 * *out untouched if [off, off+size) is out of range. */
bool command_read_u8 (const command_t *cmd, size_t off, uint8_t  *out);
bool command_read_i8 (const command_t *cmd, size_t off, int8_t   *out);
bool command_read_u16(const command_t *cmd, size_t off, uint16_t *out);
bool command_read_i16(const command_t *cmd, size_t off, int16_t  *out);
bool command_read_u32(const command_t *cmd, size_t off, uint32_t *out);
bool command_read_i32(const command_t *cmd, size_t off, int32_t  *out);

#endif /* ROVER_CORE_COMMAND_H */
