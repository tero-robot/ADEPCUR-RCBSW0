#ifndef ROVER_CORE_CRC8_H
#define ROVER_CORE_CRC8_H

#include <stddef.h>
#include <stdint.h>

/**
 * CRC-8 as used by `simpleprotocol`.
 *
 * Parameters: polynomial 0x31, initial value 0xFF, no input/output reflection,
 * no final XOR (this is CRC-8/NRSC-5; the check value for the ASCII string
 * "123456789" is 0xF7). Computed MSB-first.
 */
uint8_t crc8(const uint8_t *data, size_t len);

#endif /* ROVER_CORE_CRC8_H */
