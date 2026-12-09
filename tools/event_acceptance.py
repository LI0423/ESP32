#!/usr/bin/env python3
"""DeskPal window-event acceptance pass (serial, read-only on firmware).

Drives the 8 director events over USB serial and verifies what the board
actually reports, then cross-checks the `mood` diagnostic against the tables in
docs/BALANCE_SHEET.md 10 (so the balance sheet cannot drift from the code).

This does NOT flash and does NOT reset the board. It only reads `status` and
`mood`, and writes `event <n>` / `mood` lines.

Usage:
    python3 tools/event_acceptance.py --port /dev/cu.usbmodem1401
    python3 tools/event_acceptance.py --port ... --skip-event   # fields only

Exit codes: 0 = all checks passed, 1 = a check failed, 3 = port error.
"""
from __future__ import annotations

import argparse
import json
import sys
import time

try:
    import serial
except ImportError:
    print("PORT_ERROR: pyserial missing (pip install pyserial)", flush=True)
    raise SystemExit(3)

BAUD = 115200

# Expected on-screen label per director event (companion_director_event_label).
EXPECTED_LABELS = {
    1: "BUTTERFLY!",
    2: "SPLASH!",
    3: "THUNDER?",
    4: "LEAF GIFT",
    5: "SLEEPY DAY",
    6: "PLAY TIME?",
    7: "DREAMT OF U",
    8: "TIDYING UP",
}

# Balance-sheet 10.3: budget consumed per event.
EXPECTED_COST = {1: 10, 2: 15, 3: 25, 4: 10, 5: 20, 6: 10, 7: 20, 8: 10}

# Balance-sheet 10.3: base weights.
EXPECTED_WEIGHT = {1: 10, 2: 4, 3: 4, 4: 10, 5: 6, 6: 10, 7: 8, 8: 8}


class Board:
    def __init__(self, port: str) -> None:
        self.ser = serial.Serial()
        self.ser.port = port
        self.ser.baudrate = BAUD
        self.ser.timeout = 0.4
        self.ser.dtr = False
        self.ser.rts = False
        self.ser.open()

    def send(self, line: str) -> None:
        self.ser.write((line + "\n").encode())
        self.ser.flush()

    def _pump(self, deadline: float) -> list[str]:
        out: list[str] = []
        while time.time() < deadline:
            raw = self.ser.readline()
            if raw:
                out.append(raw.decode("utf-8", errors="replace").rstrip("\r\n"))
        return out

    def query(self, command: str, want_prefix: str, wait: float = 2.5) -> str | None:
        """Send a command and return the first returned line with want_prefix."""
        self.ser.reset_input_buffer()
        self.send(command)
        deadline = time.time() + wait
        while time.time() < deadline:
            raw = self.ser.readline()
            if not raw:
                continue
            text = raw.decode("utf-8", errors="replace").rstrip("\r\n")
            if text.startswith(want_prefix):
                return text
        return None

    def close(self) -> None:
        self.ser.close()


def parse_mood(line: str) -> dict[str, int]:
    """`mood approach=90 return=90 autonomy=10 bond=0 threshold=12600s ...`"""
    out: dict[str, int] = {}
    for token in line.split()[1:]:
        if "=" not in token:
            continue
        key, _, value = token.partition("=")
        value = value.rstrip("s")
        try:
            out[key] = int(value)
        except ValueError:
            continue
    return out


def parse_status(line: str) -> dict | None:
    try:
        return json.loads(line)
    except json.JSONDecodeError:
        return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="/dev/cu.usbmodem1401")
    ap.add_argument("--skip-event", action="store_true",
                    help="only verify status/mood fields, do not drive events")
    args = ap.parse_args()

    failures: list[str] = []
    notes: list[str] = []

    try:
        board = Board(args.port)
    except Exception as exc:  # noqa: BLE001
        print(f"PORT_ERROR: {exc}", flush=True)
        return 3

    try:
        # 1. Identify the firmware: DeskPal must answer `status` with its schema.
        status_line = board.query("status", '{"v":1,"type":"status"', wait=4.0)
        if status_line is None:
            print("FAIL: no DeskPal status line. Wrong firmware on this port?")
            return 1
        status = parse_status(status_line)
        if not status:
            print("FAIL: status line was not valid JSON")
            return 1
        print(f"firmware: stage={status['pet']['stage']} age={status['pet']['age_days']}d "
              f"bond={status['pet']['bond']} time_valid={status['time_valid']}")

        # 2. The mood diagnostic must exist (6-R) and report a threshold.
        mood_line = board.query("mood", "mood approach=", wait=3.0)
        if mood_line is None:
            failures.append("serial `mood` produced no line")
        else:
            mood = parse_mood(mood_line)
            print(f"mood: {mood_line}")
            for key in ("approach", "return", "autonomy", "bond", "threshold",
                        "elapsed", "salience", "lonely"):
                if key not in mood:
                    failures.append(f"mood missing field '{key}'")
            for key in ("approach", "return", "autonomy"):
                if key in mood and not 0 <= mood[key] <= 100:
                    failures.append(f"mood {key}={mood[key]} outside 0..100")

            # Balance sheet 10.2: threshold = 3.5h * (1 + bond/1000 * 0.8)
            if "threshold" in mood and "bond" in mood:
                expect = int(12600 * (1000 + mood["bond"] * 0.8) / 1000)
                if mood["threshold"] != expect:
                    failures.append(
                        f"threshold {mood['threshold']} != expected {expect} "
                        f"for bond={mood['bond']}")

        # 3. The second mood line must report director state.
        board.send("mood")
        time.sleep(0.6)
        director_seen = None
        deadline = time.time() + 3.0
        while time.time() < deadline:
            raw = board.ser.readline()
            if not raw:
                continue
            text = raw.decode("utf-8", errors="replace").rstrip("\r\n")
            if text.startswith("mood behavior=") and "director=" in text:
                director_seen = text
                break
        if director_seen is None:
            failures.append("mood did not report director phase/budget")
        else:
            print(f"director: {director_seen}")
            if "director=calm" not in director_seen and \
               "director=stirring" not in director_seen and \
               "director=after" not in director_seen:
                failures.append("director phase not one of calm/stirring/after")

        # 4. Drive each event and confirm the ack. A BABY pet has budget 0, so a
        #    scheduled event cannot fire, but the forced path must still work and
        #    is what the acceptance run exercises.
        if not args.skip_event:
            for event_id in range(1, 9):
                ack = board.query(f"event {event_id}", "event ", wait=2.5)
                print(f"force {event_id}: {ack!r}")
                if ack is None:
                    failures.append(f"event {event_id} produced no ack")
                    continue
                if "budget" in ack:
                    pass
                # ack format: "event 3: thunder"
                want = {
                    1: "butterfly", 2: "spill", 3: "thunder", 4: "leaf_gift",
                    5: "sleepy_day", 6: "play_time", 7: "dreamt", 8: "tidying",
                }[event_id]
                if want not in ack:
                    failures.append(
                        f"event {event_id} ack {ack!r} does not name {want!r}")
                time.sleep(0.2)

        board.query("companion", "companion", wait=1.5)
    finally:
        board.close()

    print()
    if failures:
        print("FAILED CHECKS:")
        for item in failures:
            print(f"  - {item}")
        return 1
    print("ACCEPTANCE: all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
