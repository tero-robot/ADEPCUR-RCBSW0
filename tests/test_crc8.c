#include "check.h"
#include "rover_core/crc8.h"

static void run_tests(void)
{
    /* Authoritative check value for CRC-8/NRSC-5 (poly 0x31, init 0xFF). */
    const uint8_t check[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK_EQ(crc8(check, sizeof check), 0xF7);

    /* Empty input returns the init value. */
    CHECK_EQ(crc8((const uint8_t *)"", 0), 0xFF);

    /* A single-byte change must change the CRC (avalanche sanity). */
    const uint8_t a[] = {0x01, 0x02, 0x03};
    const uint8_t b[] = {0x01, 0x02, 0x04};
    CHECK(crc8(a, sizeof a) != crc8(b, sizeof b));

    /* Determinism. */
    CHECK_EQ(crc8(a, sizeof a), crc8(a, sizeof a));
}

TEST_MAIN()
