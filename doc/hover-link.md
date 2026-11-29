# Hoverboard link (Blackpill ↔ hoverboard mainboard)

The Blackpill is the brain; the hoverboard mainboard running
[`ADEPCUR-HOVER`](../../ADEPCUR-HOVER) (FOC firmware fork, `VARIANT_ADEPCUR`) is
the ESC. They talk over a dedicated UART using **the same language as the
ground link**: `simpleprotocol` framing with CRC-8, `payload[0]` = opcode,
little-endian fields.

There is no shared code between the two repos. The two sides are hand-mirrored:

| | Blackpill (`ADEPCUR-RCBSW0`) | Hoverboard (`ADEPCUR-HOVER`) |
|---|---|---|
| opcodes / layout | `lib/rover_core/include/rover_core/protocol.h` | `Inc/roverlink.h` |
| codec | `lib/rover_core/src/hover_link.c` | `Src/roverlink.c` |
| host test | `tests/test_hover_link.c` | `tests/test_roverlink.c` |

**Change both sides together.**

## Physical

On the rover: the hoverboard's **right** sideboard cable (USART3), since 2026-11-09.
That is the *hoverboard's* USART3. On the Blue Pill, USART3 (PB10/PB11) is **not
free**: since `tarea/usart3-oido` it is a second ground link to the ESP32-S3
([`ground-links.md`](ground-links.md)). The Blackpill/Blue Pill side of this
link stays on USART2 PA2/PA3.
Selectable on the hoverboard with `ADEPCUR_ROVERLINK_USART` in `Inc/config.h`
(2 = left, 3 = right) **and** `BOOT_HOVER_UART` in ADEPCUR-BOOT's F103 port
(the bootloader must listen on the same cable); the Blackpill side doesn't change.

| Blackpill | | Hoverboard, left cable | Hoverboard, right cable (rover) |
|---|---|---|---|
| PA2 (USART2 TX) | → | PA3 (USART2 RX) | PB11 (USART3 RX) |
| PA3 (USART2 RX) | ← | PA2 (USART2 TX) | PB10 (USART3 TX) |
| GND | — | GND | GND |

- 115200 8N1, 3.3 V logic on both ends, no level shifting.
- The sideboard connectors also carry **~15 V**. That pin must **not** be
  connected to the Blackpill. The hoverboard's PA2/PA3 are not 5 V tolerant —
  irrelevant with the 3.3 V Blackpill, but don't hang a 5 V adapter on them.
- Confirm connector pinout with a multimeter: it depends on the board revision
  (see the schematics in `ADEPCUR-HOVER/docs/`).
- Blackpill side: build with `-DUSE_HOVERBOARD=ON` (the default).
  Hoverboard side: `make -e VARIANT=VARIANT_ADEPCUR`.

## Framing

```
+------+------+-----+-------------+------+------+
| 0x40 | 0x3C | LEN | PAYLOAD     | CRC8 | 0x0A |
+------+------+-----+-------------+------+------+
```

CRC-8/NRSC-5 (poly `0x31`, init `0xFF`, no reflection, no final XOR) over the
payload only. Check value for `"123456789"` is `0xF7`. Identical to the ground
link (see [`protocol.md`](protocol.md)).

Opcode ranges are disjoint from the ground link (`0x1x` / `0x9x` vs
`0x0x` / `0x8x`), so a frame on the wrong wire is rejected rather than misread.

## `TC_HOVER_DRIVE` (0x10) — Blackpill → hoverboard

Sent every `CONTROL_TICK_MS` (20 ms), and immediately when the command changes.

| Off | Size | Field | |
|---:|---:|---|---|
| 0 | 1 | opcode `0x10` | |
| 1 | 1 | flags | bit0 `ENABLE` |
| 2 | 2 | left (i16) | `[-1000, 1000]`, + = forward |
| 4 | 2 | right (i16) | `[-1000, 1000]`, + = forward |

Example, enable + left 0.5 / right −0.25:

```
40 3C 06 10 01 F4 01 06 FF <crc> 0A
```

- **left/right** are `motion_control`'s outputs, already gated by ARM and the
  comms-loss failsafe. They map 1:1 onto the hoverboard's ±1000 input range;
  what that means physically depends on its `CTRL_MOD_REQ` (voltage, speed or
  torque mode) and `N_MOT_MAX` / `I_MOT_MAX`.
- **ENABLE** follows ARM. With ENABLE = 0 the hoverboard de-energises the
  motors (freewheel). When ENABLE comes back, it re-enables only once the
  command is near zero (|cmd| < 50), so arming never jump-starts the wheels.
- No mixing on the hoverboard (`TANK_STEERING`): each side is commanded
  independently, same as the L298N path. Steering/mixing stays client-side.

## `TM_HOVER_FB` (0x90) — hoverboard → Blackpill

Sent every 20 ms (26-byte frame ≈ 2.3 ms on the wire).

| Off | Size | Field | |
|---:|---:|---|---|
| 0 | 1 | opcode `0x90` | |
| 1 | 1 | flags | bit0 `ENABLED`, bit1 `TIMEOUT`, bit2 `FAULT_L`, bit3 `FAULT_R` |
| 2 | 1 | err_l (u8) | FOC `z_errCode`, left (0 = ok) |
| 3 | 1 | err_r (u8) | right |
| 4 | 2 | speed_l (i16) | rpm, + = forward |
| 6 | 2 | speed_r (i16) | rpm, + = forward |
| 8 | 2 | odom_l (u16) | hall ticks modulo 9000, + = forward |
| 10 | 2 | odom_r (u16) | |
| 12 | 2 | bat_cv (u16) | battery V × 100 |
| 14 | 2 | temp_dc (i16) | board °C × 10 |
| 16 | 2 | curr_l (i16) | left DC-link current, A × 100 |
| 18 | 2 | curr_r (i16) | right |
| 20 | 1 | rx_count (u8) | valid `TC_HOVER_DRIVE` frames received (wraps) |

- Odometry: 900 hall ticks per wheel turn, counters wrap at 9000 (10 turns).
  The Blackpill unwraps them into 32-bit totals (shortest-step delta, valid up
  to 4500 ticks between samples — orders of magnitude above anything physical
  at 20 ms). With a 6.5" wheel (0.518 m circumference) one tick ≈ 0.58 mm.
- `rx_count` lets the Blackpill confirm the hoverboard is actually receiving
  its commands, not just that the hoverboard is alive.

## Firmware updates through this link

The ESP32 updates the hoverboard over this same wire (ADEPCUR-BOOT):

1. ESP → Blackpill `TC_HOVER_BRIDGE` (0x30, key `0xB007ADE0`): the Blackpill disarms,
   stops sending `TC_HOVER_DRIVE` and stops publishing telemetry, and forwards raw
   bytes ground UART ↔ hover UART. After 3 s with no ground bytes it resets.
2. ESP → (bridge) → hoverboard `0x20` + key `0xB007ADE2`: the hoverboard app kills the
   motors and jumps (no reset: power latch) to its bootloader.
3. ESP talks the ADEPCUR-BOOT protocol to the hoverboard bootloader through the bridge.

Keys differ per board so a frame on the wrong board is ignored instead of resetting it.

## Safety, layer by layer

| Fault | Who notices | Reaction |
|---|---|---|
| Phone/ESP stops sending `SET_THROTTLE` | Blackpill `motion_control` (1 s) | outputs → 0, stays armed |
| Blackpill dies / cable cut | hoverboard serial timeout (0.8 s) | motors disabled (freewheel) + 3 beeps; needs ENABLE again |
| Hoverboard dies / cable cut | Blackpill `hover_link` (200 ms) | `hover_link = 0` in TM_STATE, live fields read 0 |
| Corrupted bytes | CRC-8 on both sides | frame dropped, decoder resyncs |
| Hoverboard firmware hangs | IWDG on the hoverboard (~100 ms) | reset, motors off |

## In TM_STATE

`hover_service` appends its fields to the ground-link `TM_STATE` (1 Hz); see
[`protocol.md`](protocol.md). Speeds, flags and errors read 0 while the link is
down so stale values are never reported as live.

## Bench checklist (not yet verified on hardware)

1. Wheels off the ground; lower `N_MOT_MAX` / `I_MOT_MAX` on the hoverboard
   first (see `ADEPCUR-HOVER/README.ADEPCUR.md`).
2. Hoverboard alone, Blackpill unplugged: 3 beeps (serial timeout), motors stay
   off.
3. Connect, disarmed: beeping stops, `hover_link = 1`, `rx_count` advancing,
   battery voltage plausible.
4. ARM with throttle 0: two short beeps (motors enabled). Small positive throttle
   on each side → that wheel turns **forward** and `speed_*` / `odom_*` grow
   **positive**. If a side is mirrored, fix it with `INVERT_L/R_DIRECTION` on
   the hoverboard (speeds/odometry follow it), not client-side.
5. Unplug the Blackpill TX wire while driving: wheels freewheel within ~0.8 s.
