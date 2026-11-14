"""Sniffer de una UART del rover: muestra los frames simpleprotocol decodificados.

    python uart_sniff.py --port COM6                 # Windows
    python uart_sniff.py --port /dev/ttyUSB0 --raw   # + bytes crudos en hex
    python uart_sniff.py --port COM6 --seconds 5     # corta solo a los 5 s

Solo LEE (no transmite nada). Ojo con qué línea estás escuchando: un adaptador
USB-serie lee su pin RX, o sea lo que TRANSMITE la placa conectada a él. Por
ejemplo, enchufado al ESP32-CAM ves lo que el ESP le manda al Blackpill (TX=GPIO1),
no lo que el Blackpill contesta.

Entiende el enlace de tierra (TC_LED/ARM/SET_THROTTLE, TM_STATE) y el del
hoverboard (TC_HOVER_DRIVE, TM_HOVER_FB). Lo que no sea un frame válido (logs
de arranque del ESP, ruido) se muestra como texto/hex para que se vea igual.
"""
from __future__ import annotations

import argparse
import struct
import sys
import time

from rover_protocol import (TC_ARM, TC_LED, TC_SET_THROTTLE, TM_STATE, THROTTLE_SCALE,
                            FrameDecoder, parse_tm)

TC_HOVER_DRIVE = 0x10
TM_HOVER_FB = 0x90


def describe(p: bytes) -> str:
    op = p[0]
    try:
        if op == TC_LED and len(p) == 2:
            return f"TC_LED          {'ON' if p[1] else 'OFF'}"
        if op == TC_ARM and len(p) == 2:
            return f"TC_ARM          {'ARM' if p[1] else 'DISARM'}"
        if op == TC_SET_THROTTLE and len(p) == 5:
            l, r = struct.unpack("<hh", p[1:5])
            return f"TC_SET_THROTTLE L={l / THROTTLE_SCALE:+.3f} R={r / THROTTLE_SCALE:+.3f}"
        if op == TM_STATE:
            tm = parse_tm(p)
            if tm:
                s = (f"TM_STATE        obt={tm.obt}s st={tm.status_str} led={tm.led} arm={tm.arm} "
                     f"fs={tm.failsafe} L={tm.throttle_l:+.3f} R={tm.throttle_r:+.3f}")
                if tm.hover:
                    h = tm.hover
                    s += (f" | hover link={h.link} flags=0x{h.flags:02X} rpm={h.speed_l}/{h.speed_r} "
                          f"odom={h.odom_l}/{h.odom_r} bat={h.bat_v:.2f}V temp={h.temp_c:.1f}C")
                return s
        if op == TC_HOVER_DRIVE and len(p) == 6:
            fl, l, r = struct.unpack("<Bhh", p[1:6])
            return f"TC_HOVER_DRIVE  en={fl & 1} L={l} R={r}"
        if op == TM_HOVER_FB and len(p) == 21:
            (fl, el, er, sl, sr, ol, orr, bat, temp, cl, cr, rx) = struct.unpack("<BBBhhHHHhhhB", p[1:21])
            return (f"TM_HOVER_FB     flags=0x{fl:02X} err={el}/{er} rpm={sl}/{sr} odom={ol}/{orr} "
                    f"bat={bat / 100:.2f}V temp={temp / 10:.1f}C I={cl / 100:.2f}/{cr / 100:.2f}A rx={rx}")
    except struct.error:
        pass
    return f"op=0x{op:02X} len={len(p)} {p.hex(' ')}"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--raw", action="store_true", help="mostrar también cada byte recibido en hex")
    ap.add_argument("--seconds", type=float, default=0, help="cortar a los N segundos (0 = hasta Ctrl+C)")
    ap.add_argument("--every", type=int, default=1,
                    help="mostrar 1 de cada N frames iguales consecutivos (el ESP manda ~10/s)")
    args = ap.parse_args()

    try:
        import serial  # pyserial
    except ImportError:
        print("Falta pyserial: pip install pyserial", file=sys.stderr)
        return 2

    # dsrdtr/rtscts off y DTR/RTS bajos: en las placas con auto-reset (ESP32-CAM-MB)
    # abrir el puerto con DTR/RTS activos resetea o mete al ESP en modo descarga.
    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout = args.port, args.baud, 0.1
    ser.dtr = False
    ser.rts = False
    ser.open()

    dec = FrameDecoder()
    junk = bytearray()
    last_desc, repeat = None, 0
    t0 = time.monotonic()
    print(f"Escuchando {args.port} @ {args.baud} (Ctrl+C para salir)")
    try:
        while not args.seconds or time.monotonic() - t0 < args.seconds:
            data = ser.read(256)
            if args.raw and data:
                print(f"  raw: {data.hex(' ')}")
            for b in data:
                payload = dec.push(b)
                if payload is None:
                    if dec._state == FrameDecoder.IDLE and b != 0x40:
                        junk.append(b)
                    continue
                if junk:
                    txt = junk.decode("ascii", "replace").strip()
                    print(f"  [no-frame {len(junk)} B] {txt if txt.isprintable() else junk.hex(' ')}")
                    junk.clear()
                desc = describe(payload)
                repeat = repeat + 1 if desc == last_desc else 0
                last_desc = desc
                if repeat % max(args.every, 1) == 0:
                    t = time.monotonic() - t0
                    print(f"{t:8.3f}  {desc}" + (f"  (x{repeat + 1})" if repeat else ""))
    except KeyboardInterrupt:
        pass
    finally:
        ser.close()
    print(f"\nframes OK: {dec.frames_ok}   errores de framing: {dec.errors}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
