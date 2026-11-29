# Firmware architecture

## Goals

From the spec: a modular, **service-oriented** firmware where new capabilities
(wheel odometry + PID, IMU + Madgwick, battery monitor, …) can be added as
self-contained units, and where the **uplink** (received commands) is cleanly
separated from the **downlink** (published telemetry) so services never deal
with frame validation or transmit arbitration.

## Layers

```
            ┌──────────────────────────────────────────────────────────┐
 hardware   │  drivers/  led · motor (L298N) · uart (USART1 + ISR)      │
independent │  board/    clock tree, pin map (config.h)                 │
   ▲        ├──────────────────────────────────────────────────────────┤
   │  app/  │  services (sys, motion) · link_uart · FreeRTOS tasks      │
   │        ├──────────────────────────────────────────────────────────┤
   │ core   │  lib/rover_core  (NO HAL, NO RTOS — unit-tested on host)  │
   │        │  frame · crc8 · command · telemetry · registry ·          │
   │        │  uplink · downlink · motion_control · service · link      │
   └────────┴──────────────────────────────────────────────────────────┘
```

`lib/rover_core` is portable C11 with **no** hardware or RTOS dependency, so the
protocol codec, the service framework and the motion logic are compiled and
unit-tested on a PC (`tests/`, run with `ctest`). The `src/` layer is the thin,
target-specific part: register-level drivers and the FreeRTOS glue.

## Uplink / downlink split

```
 RX ISR ─▶ rx stream ─▶ frame_decoder ─▶ command_decode ─▶ registry_dispatch ─▶ service.on_command
                                                                     │ sets last_status
 service.publish ◀─ registry_publish_all ◀─ downlink_publish (1 Hz) ─▶ frame_encode ─▶ tx stream ─▶ UART
```

- **Uplink** (`uplink.c`): bytes → `frame_decoder` (validates sync/len/CRC/term)
  → `command_decode` → `registry_dispatch`. It owns `LAST_CMD_STATUS`.
- **Downlink** (`downlink.c`): writes the housekeeping fields (OBT, status),
  then calls each service's `publish()` to append its own fields, then frames
  and sends. Services never touch the UART.

## Service model

A service (`rover_core/service.h`) implements up to four optional hooks:

| hook          | when                       | may touch |
|---------------|----------------------------|-----------|
| `init`        | at startup                 | its own state, drivers |
| `tick`        | every control period       | its own state, drivers |
| `on_command`  | on a matching telecommand  | its own state, drivers |
| `publish`     | when telemetry is built    | the telemetry writer   |

`on_command` returns a status code, or `ROVER_NOT_HANDLED` so the registry keeps
looking. The first service to claim a command wins.

### Adding a service (example: battery monitor)

1. Create `src/app/battery_service.c` implementing the hooks (read ADC in
   `tick`, append voltage in `publish`, maybe handle a calibration command).
2. If it has non-trivial hardware-independent logic, put that in
   `lib/rover_core/…` and unit-test it (as `motion_control` does).
3. Register it in `src/app/tasks.c` (`s_services[]`) and grow the array.
4. Document its telemetry fields in `doc/protocol.md` and bump the version.

No other code changes — the registry fans out to it automatically.

## Concurrency (FreeRTOS)

Single-owner design, so no locks are needed on service state:

| owner            | owns                                             |
|------------------|--------------------------------------------------|
| `USART1` ISR     | the receive path → pushes bytes to the RX stream |
| `control` task   | **all** service state: RX decode + dispatch, the control loops (`tick`), and 1 Hz telemetry |
| `tx` task        | the transmit path → drains the TX stream to USART1 |
| `hb` task        | the onboard LED (PC13): the heartbeat/liveness indicator |

On the Blue Pill a second ground link, USART3 (ESP32-S3), follows the same rules:
its ISR owns its RX stream and drains its TX stream (TXEIE, no extra task); the
`control` task feeds its bytes into a separate frame decoder (uplink port 1) and
TM_STATE goes out on both links through `link_fanout`. See
[`ground-links.md`](ground-links.md).

Data crosses task boundaries only through FreeRTOS stream buffers (RX and TX),
never through shared mutable state. The one cross-task variable is the LED mode:
a single volatile word set by the control task (on `TC_LED`) and read by the
heartbeat task, which is the LED GPIO's sole writer.

## Liveness (LED)

PC13 blinks at ~2 Hz by default, driven by the lowest-priority `hb` task:

- **Blinking** → the clock came up and the scheduler is running (a HardFault in
  clock/startup/`vTaskStartScheduler()` leaves it dark). This is the primary
  bring-up signal when flashing over USB with no SWD debugger.
- `TC_LED` forces the LED solid on/off, overriding the heartbeat — so the blink
  visibly stopping also confirms the uplink is working. Telemetry still reports
  the logical (commanded) LED state as 0/1.

## Safety

- Throttle is applied only while **armed**; outputs read 0 when disarmed.
- **Comms-loss failsafe**: if no `SET_THROTTLE` arrives within
  `MOTION_FAILSAFE_MS` while armed, the motors coast (the rover stays armed so a
  fresh command resumes instantly). Implemented and unit-tested in
  `motion_control`.

## Comms backends (build-time)

The transport is abstracted behind `rover_core/link.h`, and the app writes
telemetry into a stream buffer regardless of backend. Two backends exist,
selected with the `USE_USB_CDC` CMake option:

| build | RX path | TX path | appears as |
|-------|---------|---------|------------|
| `USE_USB_CDC=OFF` (default) | `USART1` ISR → RX stream | `tx` task → `USART1` | `/dev/ttyUSB*` (USB-TTL) or the ESP32 bridge |
| `USE_USB_CDC=ON` | `usb` task (TinyUSB CDC) → RX stream | `usb` task ← TX stream | `/dev/ttyACM*` (native USB, no soldering) |

Only the io layer changes: the `control` task, the services, the protocol and
the link are identical either way. The USB backend is TinyUSB on the OTG-FS
(dwc2) controller; our board glue just enables the OTG clock, routes PA11/PA12
to AF10 and sets the IRQ priority — the 48 MHz USB clock is already produced by
the PLL (`PLLQ=4`). In production, USART1 goes to the ESP32 bridge.
