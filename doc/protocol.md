# ROVER communication protocol

The rover talks to the ground (directly over USB-TTL during development, or
through the ESP32 Wi-Fi bridge in production) using a small binary protocol.

The **framing** is wire-compatible with
[`nhorro/simpleprotocol`](https://github.com/nhorro/simpleprotocol), so the
existing C++/Python ground-control tooling can be reused. The **payloads**
(opcodes and fields) are rover-specific and defined below.

## Framing (`simpleprotocol`)

```
+-------+-------+-------+------------------+-------+------------+
| SYNC0 | SYNC1 |  LEN  |     PAYLOAD      | CRC8  | TERMINATOR |
| 0x40  | 0x3C  |  1B   |   LEN bytes      |  1B   |   0x0A     |
| '@'   | '<'   |1..255 |                  |       |   '\n'     |
+-------+-------+-------+------------------+-------+------------+
```

- `LEN` is the payload length in bytes (1..255).
- `CRC8` covers the **payload only** — CRC-8/NRSC-5: polynomial `0x31`, init
  `0xFF`, no reflection, no final XOR. Check value for `"123456789"` is `0xF7`.
- The decoder is a 6-state machine (`idle → sync1 → len → payload → crc → term`)
  that resynchronises on any bad sync / length / CRC / terminator.

All multi-byte fields are **little-endian**. `payload[0]` is the opcode.

## Telecommands (uplink: ground → rover)

| Opcode | Name           | Payload after opcode                | Notes |
|-------:|----------------|-------------------------------------|-------|
| `0x01` | `TC_LED`       | `u8 state`                          | 0 = off, 1 = on (diagnostic LED) |
| `0x02` | `TC_ARM`       | `u8 state`                          | 0 = disarm, 1 = arm |
| `0x03` | `TC_SET_THROTTLE` | `i16 left`, `i16 right`          | milli-units, −1000..1000 (= −1.0..1.0) |

`TC_SET_THROTTLE` is rejected with `ERR_NOT_ARMED` unless the rover is armed,
and with `ERR_RANGE` if either value is outside ±1000.

### Command status (`LAST_CMD_STATUS`)

Every telecommand produces a status, reported back in `TM_STATE`:

| Value | Meaning |
|------:|---------|
| `0`   | OK |
| `1`   | Unknown command |
| `2`   | Missing / malformed arguments |
| `3`   | Argument out of range |
| `4`   | Actuation while disarmed |
| `5`   | Internal error |
| `0xFF`| No command executed yet |

## Telemetry (downlink: rover → ground)

One `TM_STATE` frame is emitted every second.

| Opcode | Name       |
|-------:|------------|
| `0x80` | `TM_STATE` |

`TM_STATE` payload (13 bytes total, little-endian):

| Offset | Size | Field             | Source          |
|-------:|-----:|-------------------|-----------------|
| 0      | 1    | opcode (`0x80`)   | downlink        |
| 1      | 4    | OBT (u32, seconds)| downlink        |
| 5      | 1    | last_cmd_status   | downlink        |
| 6      | 1    | LED (0/1)         | `sys_service`   |
| 7      | 1    | ARM (0/1)         | `motion_service`|
| 8      | 1    | failsafe (0/1)    | `motion_service`|
| 9      | 2    | throttle_l (i16)  | `motion_service`|
| 11     | 2    | throttle_r (i16)  | `motion_service`|

Field order follows service **registration order**, so adding telemetry means
appending fields here and bumping the firmware version (`rover_core/version.h`).

## Example frames

```
ARM:               40 3C 02 02 01 <crc> 0A
SET_THROTTLE 0.5,-0.25:
                   40 3C 05 03 F4 01 06 FF <crc> 0A
                            ^op ^500 (LE) ^-250 (LE)
```

## Talking to it from Python

The `simpleprotocolpy` package (from the same repo) encodes/decodes the frames;
you only supply the payloads above. Sketch:

```python
import simpleprotocol as sp
import struct

enc = sp.Encoder()
# ARM
tx(enc.encode(bytes([0x02, 0x01])))
# SET_THROTTLE 0.5, -0.25  -> milli-units 500, -250
tx(enc.encode(bytes([0x03]) + struct.pack("<hh", 500, -250)))

dec = sp.Decoder()
for b in rx_bytes:
    if dec.push(b):                       # complete, CRC-valid frame
        p = dec.payload
        if p[0] == 0x80:                  # TM_STATE
            obt, status, led, arm, fs, l, r = struct.unpack("<IBBBBhh", p[1:])
```
