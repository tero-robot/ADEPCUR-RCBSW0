#include "rover_core/command.h"

bool command_decode(const uint8_t *payload, size_t payload_len, command_t *cmd)
{
    if (payload_len == 0) {
        return false;
    }
    cmd->opcode = payload[0];
    cmd->data = payload + 1;
    cmd->len = payload_len - 1;
    return true;
}

/* All multi-byte fields are little-endian on the wire. */

bool command_read_u8(const command_t *cmd, size_t off, uint8_t *out)
{
    if (off + 1 > cmd->len) {
        return false;
    }
    *out = cmd->data[off];
    return true;
}

bool command_read_i8(const command_t *cmd, size_t off, int8_t *out)
{
    uint8_t v;
    if (!command_read_u8(cmd, off, &v)) {
        return false;
    }
    *out = (int8_t)v;
    return true;
}

bool command_read_u16(const command_t *cmd, size_t off, uint16_t *out)
{
    if (off + 2 > cmd->len) {
        return false;
    }
    *out = (uint16_t)(cmd->data[off] | ((uint16_t)cmd->data[off + 1] << 8));
    return true;
}

bool command_read_i16(const command_t *cmd, size_t off, int16_t *out)
{
    uint16_t v;
    if (!command_read_u16(cmd, off, &v)) {
        return false;
    }
    *out = (int16_t)v;
    return true;
}

bool command_read_u32(const command_t *cmd, size_t off, uint32_t *out)
{
    if (off + 4 > cmd->len) {
        return false;
    }
    *out = (uint32_t)cmd->data[off] |
           ((uint32_t)cmd->data[off + 1] << 8) |
           ((uint32_t)cmd->data[off + 2] << 16) |
           ((uint32_t)cmd->data[off + 3] << 24);
    return true;
}

bool command_read_i32(const command_t *cmd, size_t off, int32_t *out)
{
    uint32_t v;
    if (!command_read_u32(cmd, off, &v)) {
        return false;
    }
    *out = (int32_t)v;
    return true;
}
