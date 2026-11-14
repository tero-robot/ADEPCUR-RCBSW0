"""ROVER protocol codec (simpleprotocol framing + rover opcodes).

Self-contained mirror of the firmware side (lib/rover_core + doc/protocol.md), so
this ground-control tooling has no build/runtime dependency on the C code. Wire
format is compatible with https://github.com/nhorro/simpleprotocol.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass

# ---- Framing -------------------------------------------------------------
SYNC0 = 0x40  # '@'
SYNC1 = 0x3C  # '<'
TERM = 0x0A   # '\n'

# ---- Opcodes -------------------------------------------------------------
TC_LED = 0x01
TC_ARM = 0x02
TC_SET_THROTTLE = 0x03
TM_STATE = 0x80

THROTTLE_SCALE = 1000
TM_STATUS_NONE = 0xFF

STATUS_NAMES = {
    0x00: "OK",
    0x01: "UNKNOWN_CMD",
    0x02: "ARGS",
    0x03: "RANGE",
    0x04: "NOT_ARMED",
    0x05: "INTERNAL",
    0xFF: "NONE",
}


def status_name(status: int) -> str:
    return STATUS_NAMES.get(status, f"0x{status:02X}")


def crc8(data: bytes) -> int:
    """CRC-8/NRSC-5: poly 0x31, init 0xFF, no reflection (check 0xF7)."""
    crc = 0xFF
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 0x80:
                crc = ((crc << 1) ^ 0x31) & 0xFF
            else:
                crc = (crc << 1) & 0xFF
    return crc & 0xFF


def encode_frame(payload: bytes) -> bytes:
    if not 1 <= len(payload) <= 255:
        raise ValueError(f"payload length must be 1..255, got {len(payload)}")
    return bytes([SYNC0, SYNC1, len(payload)]) + payload + bytes([crc8(payload), TERM])


class FrameDecoder:
    """Streaming decoder, a 1:1 port of the C frame_decoder state machine."""

    IDLE, SYNC1_, LEN, PAYLOAD, CRC, TERM_ = range(6)

    def __init__(self) -> None:
        self._state = self.IDLE
        self._buf = bytearray()
        self._len = 0
        self._crc = 0
        self.frames_ok = 0
        self.errors = 0
        self.last_error: str | None = None

    def _fail(self, err: str) -> None:
        self.last_error = err
        self.errors += 1
        self._state = self.IDLE

    def push(self, b: int) -> bytes | None:
        """Feed one byte; return the payload bytes when a valid frame completes."""
        st = self._state
        if st == self.IDLE:
            if b == SYNC0:
                self._state = self.SYNC1_
        elif st == self.SYNC1_:
            if b == SYNC1:
                self._state = self.LEN
            elif b == SYNC0:
                pass  # tolerate repeated SYNC0
            else:
                self._fail("bad_sync")
        elif st == self.LEN:
            if b == 0:
                self._fail("bad_len")
            else:
                self._len = b
                self._buf = bytearray()
                self._state = self.PAYLOAD
        elif st == self.PAYLOAD:
            self._buf.append(b)
            if len(self._buf) >= self._len:
                self._crc = crc8(bytes(self._buf))
                self._state = self.CRC
        elif st == self.CRC:
            if b == self._crc:
                self._state = self.TERM_
            else:
                self._fail("bad_crc")
        elif st == self.TERM_:
            if b == TERM:
                self._state = self.IDLE
                self.frames_ok += 1
                self.last_error = None
                return bytes(self._buf)
            self._fail("bad_term")
        return None


# ---- Telecommand builders ------------------------------------------------
def _milli(x: float) -> int:
    x = max(-1.0, min(1.0, x))
    return int(round(x * THROTTLE_SCALE))


def cmd_led(on: bool) -> bytes:
    return bytes([TC_LED, 1 if on else 0])


def cmd_arm(on: bool) -> bytes:
    return bytes([TC_ARM, 1 if on else 0])


def cmd_set_throttle(left: float, right: float) -> bytes:
    return bytes([TC_SET_THROTTLE]) + struct.pack("<hh", _milli(left), _milli(right))


# ---- Telemetry parsing ---------------------------------------------------
@dataclass
class HoverTm:
    """Hoverboard fields appended to TM_STATE by USE_HOVERBOARD builds (fw >= 0.2.0).
    See doc/hover-link.md. flags/err/speed read 0 while link == 0."""
    link: int
    flags: int
    err_l: int
    err_r: int
    speed_l: int      # rpm, + = forward
    speed_r: int
    odom_l: int       # cumulative hall ticks (900 per wheel turn)
    odom_r: int
    bat_v: float
    temp_c: float


@dataclass
class TmState:
    obt: int
    status: int
    led: int
    arm: int
    failsafe: int
    throttle_l: float
    throttle_r: float
    hover: HoverTm | None = None  # None on L298N builds / older firmware

    @property
    def status_str(self) -> str:
        return status_name(self.status)


_TM_STRUCT = struct.Struct("<IBBBBhh")  # obt,status,led,arm,fs,thr_l,thr_r (12 bytes)
_TM_HOVER_STRUCT = struct.Struct("<BBBhhiiHh")  # link,flags,err,spd_l,spd_r,odo_l,odo_r,bat,temp (19 bytes)


def parse_tm(payload: bytes) -> TmState | None:
    if len(payload) < 1 + _TM_STRUCT.size or payload[0] != TM_STATE:
        return None
    obt, status, led, arm, fs, l, r = _TM_STRUCT.unpack(payload[1 : 1 + _TM_STRUCT.size])
    tm = TmState(obt, status, led, arm, fs, l / THROTTLE_SCALE, r / THROTTLE_SCALE)
    off = 1 + _TM_STRUCT.size
    if len(payload) >= off + _TM_HOVER_STRUCT.size:
        link, flags, err, sl, sr, ol, orr, bat, temp = _TM_HOVER_STRUCT.unpack(
            payload[off : off + _TM_HOVER_STRUCT.size]
        )
        tm.hover = HoverTm(link, flags, err & 0x0F, err >> 4, sl, sr, ol, orr, bat / 100.0, temp / 10.0)
    return tm


def build_tm(obt, status, led, arm, failsafe, throttle_l, throttle_r) -> bytes:
    """Build a TM_STATE payload (used by the simulator and tests)."""
    return bytes([TM_STATE]) + _TM_STRUCT.pack(
        obt & 0xFFFFFFFF, status, led, arm, failsafe, _milli(throttle_l), _milli(throttle_r)
    )
