# ROVER ground control (test tooling)

Python tooling to talk to the rover over the `simpleprotocol` link, run a
bring-up **test sequence**, and produce a **report + CSV logs + plots**.

It has no dependency on the firmware build: `rover_protocol.py` is a
self-contained mirror of the on-wire protocol (see `../doc/protocol.md`).

## Files

| file                 | purpose |
|----------------------|---------|
| `rover_protocol.py`  | frame codec (CRC8, encode/decode) + opcodes + TM parsing |
| `rover_link.py`      | `SerialLink` (real board) and `SimulatedLink` (fake rover) |
| `test_sequence.py`   | the test runner: sequence → report/CSV/plots |
| `plotting.py`        | matplotlib plots, with a zero-dependency SVG fallback |
| `test_protocol.py`   | offline codec self-test (no hardware, no deps) |

## Install

```bash
pip install -r requirements.txt
```

`pyserial` is only needed for real hardware; `matplotlib` is optional (without
it, plots are written as SVG instead of PNG).

## Run

Without hardware — exercise everything against the built-in simulator:

```bash
python3 test_sequence.py --simulate
```

Against a real board (STM32 `PA9/PA10` wired to a USB-TTL adapter, 115200 8N1):

```bash
python3 test_sequence.py --port /dev/ttyUSB0 --baud 115200
```

Offline codec check (fast, always safe to run):

```bash
python3 test_protocol.py        # prints "OK"
```

## What it checks

All verified from telemetry (`TM_STATE`), so **no L298N or wheels needed** —
you only need the board powered and the UART connected:

- **Liveness** — telemetry arrives and OBT (on-board time) increments.
- **LED** — `LED_ON`/`LED_OFF` reflected in the telemetry LED bit + status OK.
- **ARM / DISARM** — reflected in the ARM bit.
- **Throttle ramp** — commands `SET_THROTTLE` from −1 → +1 (right channel
  mirrored), and checks the **telemetry throttle tracks the commanded value**
  within a tolerance. Setpoints are re-sent at `--resend-hz` so the firmware's
  comms-loss failsafe stays fed.
- **Safe stop** — throttle reads 0 after `DISARM`.

## Outputs

Written to `reports/run_<timestamp>/`:

- `report.md` — human-readable pass/fail report with tables.
- `ramp.csv` — commanded vs measured throttle per step.
- `telemetry_raw.csv` — every telemetry frame with timestamps.
- `ramp.png` (or `ramp.svg`) — commanded vs measured throttle plot.

Exit code is non-zero if any check fails (handy for CI / regression runs).

## Useful options

```
--steps N        ramp resolution (default 21: -1..+1 in 0.1 steps)
--dwell S        seconds held per step (default 1.2; keep >= telemetry period)
--resend-hz H    setpoint resend rate (default 5)
--right-same     drive right = left instead of mirrored
--sim-tm-hz H    simulator telemetry rate (default 1, matches firmware)
--no-plots       skip plot generation
```

## Extending for the speed PID

This is the harness we will reuse once tachometers + a speed PID land: the ramp
already logs commanded setpoint vs telemetry over time. Add the measured wheel
speed to `TM_STATE` (a new field, per `../doc/protocol.md`), read it in
`rover_protocol.TmState`, and plot **commanded vs measured speed** the same way
to tune and validate the controller.
