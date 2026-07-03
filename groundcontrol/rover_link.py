"""Transport layer for ground control.

Two interchangeable links share the same interface:
  - SerialLink:    talks to a real board over a serial port (pyserial).
  - SimulatedLink: an in-process fake rover that mirrors the firmware's command
                   semantics and emits TM_STATE, so the whole tool can be
                   exercised (and demoed) with no hardware attached.

Both call `on_frame(TmState, monotonic_time)` for every decoded telemetry frame.
"""
from __future__ import annotations

import struct
import threading
import time
from typing import Callable

import rover_protocol as rp

OnFrame = Callable[[rp.TmState, float], None]


class RoverLink:
    def __init__(self, on_frame: OnFrame) -> None:
        self._on_frame = on_frame

    def start(self) -> None:
        raise NotImplementedError

    def send(self, payload: bytes) -> None:
        raise NotImplementedError

    def stop(self) -> None:
        raise NotImplementedError


class SerialLink(RoverLink):
    def __init__(self, port: str, baud: int, on_frame: OnFrame) -> None:
        super().__init__(on_frame)
        self._port = port
        self._baud = baud
        self._dec = rp.FrameDecoder()
        self._stop = threading.Event()
        self._thr: threading.Thread | None = None
        self._ser = None

    def start(self) -> None:
        import serial  # imported lazily so simulate mode never needs pyserial

        self._ser = serial.Serial(self._port, self._baud, timeout=0.1)
        self._thr = threading.Thread(target=self._rx_loop, daemon=True)
        self._thr.start()

    def _rx_loop(self) -> None:
        while not self._stop.is_set():
            data = self._ser.read(64)
            if not data:
                continue
            t = time.monotonic()
            for b in data:
                payload = self._dec.push(b)
                if payload is not None:
                    tm = rp.parse_tm(payload)
                    if tm is not None:
                        self._on_frame(tm, t)

    def send(self, payload: bytes) -> None:
        self._ser.write(rp.encode_frame(payload))

    def stop(self) -> None:
        self._stop.set()
        if self._thr:
            self._thr.join(timeout=1.0)
        if self._ser:
            self._ser.close()


class SimulatedLink(RoverLink):
    """A minimal Python rover: same command handling + failsafe as the firmware."""

    def __init__(self, on_frame: OnFrame, tm_hz: float = 1.0, failsafe_ms: int = 1000) -> None:
        super().__init__(on_frame)
        self._tm_dt = 1.0 / tm_hz
        self._failsafe_ms = failsafe_ms
        self._boot = time.monotonic()
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thr: threading.Thread | None = None
        # state
        self._led = 0
        self._armed = 0
        self._tl = 0.0
        self._tr = 0.0
        self._last_cmd_ms = 0
        self._failsafe = 0
        self._status = rp.TM_STATUS_NONE

    def _now_ms(self) -> int:
        return int((time.monotonic() - self._boot) * 1000)

    def start(self) -> None:
        self._thr = threading.Thread(target=self._tm_loop, daemon=True)
        self._thr.start()

    def send(self, payload: bytes) -> None:
        with self._lock:
            self._handle(payload)

    def _handle(self, payload: bytes) -> None:
        if not payload:
            return
        op = payload[0]
        if op == rp.TC_LED and len(payload) >= 2:
            self._led = 1 if payload[1] else 0
            self._status = 0
        elif op == rp.TC_ARM and len(payload) >= 2:
            self._armed = 1 if payload[1] else 0
            if not self._armed:
                self._tl = self._tr = 0.0
                self._failsafe = 0
            self._status = 0
        elif op == rp.TC_SET_THROTTLE and len(payload) >= 5:
            if not self._armed:
                self._status = 4  # NOT_ARMED
            else:
                l, r = struct.unpack("<hh", payload[1:5])
                if abs(l) > rp.THROTTLE_SCALE or abs(r) > rp.THROTTLE_SCALE:
                    self._status = 3  # RANGE
                else:
                    self._tl = l / rp.THROTTLE_SCALE
                    self._tr = r / rp.THROTTLE_SCALE
                    self._last_cmd_ms = self._now_ms()
                    self._failsafe = 0
                    self._status = 0
        else:
            self._status = 1  # UNKNOWN_CMD

    def _tm_loop(self) -> None:
        while not self._stop.wait(self._tm_dt):
            with self._lock:
                now = self._now_ms()
                if (self._armed and self._failsafe_ms > 0
                        and (now - self._last_cmd_ms) >= self._failsafe_ms):
                    self._tl = self._tr = 0.0
                    self._failsafe = 1
                out_l = self._tl if self._armed else 0.0
                out_r = self._tr if self._armed else 0.0
                payload = rp.build_tm(now // 1000, self._status, self._led,
                                      self._armed, self._failsafe, out_l, out_r)
            tm = rp.parse_tm(payload)
            if tm is not None:
                self._on_frame(tm, time.monotonic())

    def stop(self) -> None:
        self._stop.set()
        if self._thr:
            self._thr.join(timeout=1.0)
