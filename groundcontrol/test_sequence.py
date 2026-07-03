#!/usr/bin/env python3
"""ROVER ground-control test sequence.

Runs a fixed bring-up sequence against the rover (real serial port or the
built-in simulator), verifies the behaviour from telemetry, and writes a
human-readable report, CSV logs and plots.

Examples
--------
    # No hardware: exercise everything against the simulator
    python3 test_sequence.py --simulate

    # Real board on a serial port
    python3 test_sequence.py --port /dev/ttyUSB0 --baud 115200

The throttle ramp (-1 -> +1, right channel mirrored) is the key check: it
confirms telemetry tracks the commanded setpoint, which is exactly the harness
we will reuse to validate a speed PID against the tachometers later.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import os
import threading
import time
from dataclasses import dataclass, field

import plotting
import rover_protocol as rp
from rover_link import RoverLink, SerialLink, SimulatedLink

THROTTLE_TOL = 0.02  # allowed |commanded - measured| (wire quantisation is 0.001)


# --------------------------------------------------------------------------- #
# Telemetry collection
# --------------------------------------------------------------------------- #
class Telemetry:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._new = threading.Event()
        self.t0 = time.monotonic()
        self.samples: list[tuple[float, rp.TmState]] = []

    def on_frame(self, tm: rp.TmState, t: float) -> None:
        with self._lock:
            self.samples.append((t - self.t0, tm))
        self._new.set()

    def latest(self) -> rp.TmState | None:
        with self._lock:
            return self.samples[-1][1] if self.samples else None

    def wait_first(self, timeout: float) -> rp.TmState | None:
        self._new.clear()
        if self.latest() is not None:
            return self.latest()
        self._new.wait(timeout)
        return self.latest()

    def all(self) -> list[tuple[float, rp.TmState]]:
        with self._lock:
            return list(self.samples)


# --------------------------------------------------------------------------- #
# Results
# --------------------------------------------------------------------------- #
@dataclass
class Check:
    name: str
    expected: str
    actual: str
    passed: bool


@dataclass
class RampStep:
    idx: int
    cmd_l: float
    cmd_r: float
    meas_l: float
    meas_r: float
    status: str
    passed: bool


@dataclass
class Results:
    mode: str
    checks: list[Check] = field(default_factory=list)
    ramp: list[RampStep] = field(default_factory=list)
    obt_first: int = 0
    obt_last: int = 0

    def add(self, name, expected, actual, passed) -> None:
        self.checks.append(Check(name, str(expected), str(actual), bool(passed)))

    @property
    def n_pass(self) -> int:
        return sum(c.passed for c in self.checks) + sum(s.passed for s in self.ramp)

    @property
    def n_total(self) -> int:
        return len(self.checks) + len(self.ramp)

    @property
    def ok(self) -> bool:
        return self.n_pass == self.n_total


# --------------------------------------------------------------------------- #
# Sequence steps
# --------------------------------------------------------------------------- #
def hold_setpoint(link: RoverLink, left: float, right: float,
                  duration: float, resend_hz: float) -> None:
    """Stream a setpoint for `duration` s so the comms-loss failsafe stays fed."""
    dtp = 1.0 / resend_hz
    end = time.monotonic() + duration
    while time.monotonic() < end:
        link.send(rp.cmd_set_throttle(left, right))
        time.sleep(dtp)


def run_led_test(link: RoverLink, tlm: Telemetry, res: Results, settle: float) -> None:
    for state in (True, False):
        link.send(rp.cmd_led(state))
        time.sleep(settle)
        tm = tlm.latest()
        got = tm.led if tm else -1
        res.add(f"LED {'on' if state else 'off'}", int(state), got,
                tm is not None and tm.led == int(state) and tm.status == 0)


def run_arm_test(link: RoverLink, tlm: Telemetry, res: Results, settle: float,
                 armed: bool) -> None:
    link.send(rp.cmd_arm(armed))
    time.sleep(settle)
    tm = tlm.latest()
    got = tm.arm if tm else -1
    res.add(f"{'ARM' if armed else 'DISARM'}", int(armed), got,
            tm is not None and tm.arm == int(armed) and tm.status == 0)


def run_ramp(link: RoverLink, tlm: Telemetry, res: Results, steps: int,
             dwell: float, resend_hz: float, right_same: bool) -> None:
    for i in range(steps):
        cmd_l = -1.0 + 2.0 * i / (steps - 1) if steps > 1 else 0.0
        cmd_r = cmd_l if right_same else -cmd_l
        hold_setpoint(link, cmd_l, cmd_r, dwell, resend_hz)
        tm = tlm.latest()
        meas_l = tm.throttle_l if tm else 0.0
        meas_r = tm.throttle_r if tm else 0.0
        status = tm.status_str if tm else "NONE"
        ok = (tm is not None and tm.status == 0
              and abs(meas_l - cmd_l) <= THROTTLE_TOL
              and abs(meas_r - cmd_r) <= THROTTLE_TOL)
        res.ramp.append(RampStep(i, cmd_l, cmd_r, meas_l, meas_r, status, ok))


# --------------------------------------------------------------------------- #
# Reporting
# --------------------------------------------------------------------------- #
def write_report(outdir: str, res: Results, plot_files: list[str], meta: dict) -> str:
    path = os.path.join(outdir, "report.md")
    ramp_pass = sum(s.passed for s in res.ramp)
    with open(path, "w") as f:
        f.write(f"# ROVER ground-control report\n\n")
        f.write(f"- Date: {meta['date']}\n")
        f.write(f"- Mode: **{res.mode}**\n")
        if meta.get("port"):
            f.write(f"- Port: `{meta['port']}` @ {meta['baud']} baud\n")
        f.write(f"- Result: **{'PASS' if res.ok else 'FAIL'}** "
                f"({res.n_pass}/{res.n_total} checks)\n\n")

        f.write("## Liveness\n\n")
        f.write(f"- OBT first / last: {res.obt_first} s / {res.obt_last} s "
                f"({'incrementing ✓' if res.obt_last > res.obt_first else 'NOT incrementing ✗'})\n\n")

        f.write("## Command checks\n\n")
        f.write("| Check | Expected | Actual | Result |\n|---|---|---|---|\n")
        for c in res.checks:
            f.write(f"| {c.name} | {c.expected} | {c.actual} | {'✅' if c.passed else '❌'} |\n")

        f.write(f"\n## Throttle ramp ({ramp_pass}/{len(res.ramp)} within ±{THROTTLE_TOL})\n\n")
        f.write("| # | cmd L | meas L | cmd R | meas R | status | ok |\n|--:|--:|--:|--:|--:|:--|:-:|\n")
        for s in res.ramp:
            f.write(f"| {s.idx} | {s.cmd_l:+.2f} | {s.meas_l:+.2f} | "
                    f"{s.cmd_r:+.2f} | {s.meas_r:+.2f} | {s.status} | "
                    f"{'✅' if s.passed else '❌'} |\n")

        if plot_files:
            f.write("\n## Plots\n\n")
            for pf in plot_files:
                f.write(f"![{os.path.basename(pf)}]({os.path.basename(pf)})\n\n")
        f.write("\n## Files\n\n- `ramp.csv`\n- `telemetry_raw.csv`\n")
    return path


def write_csvs(outdir: str, res: Results, tlm: Telemetry) -> None:
    with open(os.path.join(outdir, "ramp.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["step", "cmd_l", "cmd_r", "meas_l", "meas_r", "status", "ok"])
        for s in res.ramp:
            w.writerow([s.idx, f"{s.cmd_l:.3f}", f"{s.cmd_r:.3f}",
                        f"{s.meas_l:.3f}", f"{s.meas_r:.3f}", s.status, int(s.passed)])
    with open(os.path.join(outdir, "telemetry_raw.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["t_s", "obt", "status", "led", "arm", "failsafe", "thr_l", "thr_r"])
        for t, tm in tlm.all():
            w.writerow([f"{t:.3f}", tm.obt, tm.status_str, tm.led, tm.arm,
                        tm.failsafe, f"{tm.throttle_l:.3f}", f"{tm.throttle_r:.3f}"])


def make_plots(outdir: str, res: Results) -> list[str]:
    files: list[str] = []
    idx = [s.idx for s in res.ramp]
    if idx:
        ramp = plotting.line_chart(
            os.path.join(outdir, "ramp"),
            "Throttle ramp: commanded vs telemetry", "ramp step", "throttle",
            [
                ("Commanded L", "#1f77b4", idx, [s.cmd_l for s in res.ramp]),
                ("Measured L", "#1f77b4", idx, [s.meas_l for s in res.ramp]),
                ("Commanded R", "#d62728", idx, [s.cmd_r for s in res.ramp]),
                ("Measured R", "#d62728", idx, [s.meas_r for s in res.ramp]),
            ],
            yrange=(-1.1, 1.1),
        )
        files.append(ramp)
    return files


# --------------------------------------------------------------------------- #
# Main
# --------------------------------------------------------------------------- #
def main() -> int:
    ap = argparse.ArgumentParser(description="ROVER ground-control test sequence")
    ap.add_argument("--port", help="serial port, e.g. /dev/ttyUSB0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--simulate", action="store_true", help="use the built-in fake rover")
    ap.add_argument("--steps", type=int, default=21, help="ramp steps (-1..+1)")
    ap.add_argument("--dwell", type=float, default=1.2, help="seconds held per ramp step")
    ap.add_argument("--resend-hz", type=float, default=5.0, help="setpoint resend rate")
    ap.add_argument("--settle", type=float, default=1.2, help="settle time after LED/ARM")
    ap.add_argument("--right-same", action="store_true", help="right = left (default: mirrored)")
    ap.add_argument("--outdir", default=os.path.join(os.path.dirname(__file__), "reports"))
    ap.add_argument("--sim-tm-hz", type=float, default=1.0, help="simulator telemetry rate")
    ap.add_argument("--no-plots", action="store_true")
    args = ap.parse_args()

    if not args.simulate and not args.port:
        ap.error("provide --port or use --simulate")

    tlm = Telemetry()
    if args.simulate:
        link: RoverLink = SimulatedLink(tlm.on_frame, tm_hz=args.sim_tm_hz)
        mode = "SIMULATED"
    else:
        link = SerialLink(args.port, args.baud, tlm.on_frame)
        mode = "SERIAL"

    res = Results(mode=mode)
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
    outdir = os.path.join(args.outdir, f"run_{stamp}")
    os.makedirs(outdir, exist_ok=True)

    link.start()
    try:
        print(f"[gc] waiting for telemetry ({mode}) ...")
        first = tlm.wait_first(timeout=5.0)
        if first is None:
            print("[gc] ERROR: no telemetry received (is the board powered / wired?)")
            res.add("telemetry received", "yes", "no", False)
            raise SystemExit(2)
        res.obt_first = first.obt
        print(f"[gc] link up. OBT={first.obt}s status={first.status_str}")

        run_led_test(link, tlm, res, args.settle)
        run_arm_test(link, tlm, res, args.settle, armed=True)
        print(f"[gc] ramping throttle in {args.steps} steps ...")
        run_ramp(link, tlm, res, args.steps, args.dwell, args.resend_hz, args.right_same)
        run_arm_test(link, tlm, res, args.settle, armed=False)

        last = tlm.latest()
        res.obt_last = last.obt if last else res.obt_first
        res.add("motors stopped after DISARM", "0.00 / 0.00",
                f"{last.throttle_l:+.2f} / {last.throttle_r:+.2f}" if last else "n/a",
                last is not None and abs(last.throttle_l) < 1e-3 and abs(last.throttle_r) < 1e-3)
    finally:
        link.stop()

    plot_files = [] if args.no_plots else make_plots(outdir, res)
    write_csvs(outdir, res, tlm)
    report = write_report(outdir, res, plot_files,
                          {"date": dt.datetime.now().isoformat(timespec="seconds"),
                           "port": args.port, "baud": args.baud})

    print(f"\n[gc] {'PASS' if res.ok else 'FAIL'}: {res.n_pass}/{res.n_total} checks")
    print(f"[gc] report : {report}")
    for pf in plot_files:
        print(f"[gc] plot   : {pf}")
    return 0 if res.ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
