#!/usr/bin/env python3
"""Offline self-test for the Python protocol codec (no hardware, no deps).

Verifies the Python side matches the firmware's simpleprotocol implementation.
Run: python3 test_protocol.py
"""
import struct
import sys

import rover_protocol as rp


def main() -> int:
    fails = 0

    def check(cond, msg):
        nonlocal fails
        if not cond:
            fails += 1
            print(f"FAIL: {msg}")

    # CRC check value must match the C side (CRC-8/NRSC-5).
    check(rp.crc8(b"123456789") == 0xF7, "crc8('123456789') != 0xF7")

    # Frame encode has the expected structure.
    payload = bytes([rp.TC_SET_THROTTLE]) + struct.pack("<hh", 500, -300)
    frame = rp.encode_frame(payload)
    check(frame[0] == rp.SYNC0 and frame[1] == rp.SYNC1, "sync bytes")
    check(frame[2] == len(payload), "length byte")
    check(frame[-1] == rp.TERM, "terminator")
    check(frame[-2] == rp.crc8(payload), "crc byte")

    # Round-trip through the decoder, byte by byte, with leading garbage.
    dec = rp.FrameDecoder()
    out = None
    for b in b"\x00\xff" + frame:
        r = dec.push(b)
        if r is not None:
            out = r
    check(out == payload, "decode round-trip")
    check(dec.frames_ok == 1, "frames_ok == 1")

    # A corrupted CRC is rejected and the decoder recovers on the next frame.
    dec = rp.FrameDecoder()
    bad = bytearray(frame)
    bad[-2] ^= 0xFF
    for b in bad:
        dec.push(b)
    check(dec.last_error == "bad_crc", "bad crc detected")
    for b in frame:
        r = dec.push(b)
    check(dec.frames_ok == 1 and r == payload, "recovered after bad crc")

    # Command builders + TM parse.
    check(rp.cmd_led(True) == bytes([rp.TC_LED, 1]), "cmd_led")
    check(rp.cmd_arm(False) == bytes([rp.TC_ARM, 0]), "cmd_arm")
    check(rp.cmd_set_throttle(2.0, -0.25) == bytes([rp.TC_SET_THROTTLE]) +
          struct.pack("<hh", 1000, -250), "cmd_set_throttle clamp/scale")

    tm_payload = rp.build_tm(obt=42, status=0, led=1, arm=1, failsafe=0,
                             throttle_l=0.5, throttle_r=-0.25)
    tm = rp.parse_tm(tm_payload)
    check(tm is not None, "parse_tm")
    check(tm.obt == 42 and tm.led == 1 and tm.arm == 1, "tm fields")
    check(abs(tm.throttle_l - 0.5) < 1e-6 and abs(tm.throttle_r + 0.25) < 1e-6, "tm throttle")
    check(len(tm_payload) == 13, "TM_STATE length == 13")

    print("OK" if fails == 0 else f"{fails} failure(s)")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
