# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise an already built offline reviewer with two synthetic logs."""

import argparse
from datetime import datetime, timedelta
import json
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

from run_portable import LOG


def generate(first, second):
    # 421 pulls with a 64-pull overlap. Each has 256 KiB of skippable data.
    filler = b"SPELL_DAMAGE,".ljust(127, b"x") + b"\n"
    with first.open("wb") as a, second.open("wb") as b:
        for i in range(421):
            start = datetime(2026, 12, 31, 12) + timedelta(minutes=i)
            end = start + timedelta(seconds=15)
            pull = f'{start:%m/%d/%Y %H:%M:%S}.000  ENCOUNTER_START,42,"Test",16,20,3004\n'
            result = f'{end:%m/%d/%Y %H:%M:%S}.000  ENCOUNTER_END,42,"Test",16,20,{int(i == 420)},15000\n'
            block = pull.encode() + filler * 2048 + result.encode()
            if i < 256:
                a.write(block)
            if i >= 192:
                b.write(block)


def stress(exe, first, second):
    empty = first.with_name("empty.txt")
    empty.touch()
    generate(first, second)
    command = [exe, first, "--also", second, "--jsonl"]
    for label, args in [("empty", [exe, empty]), ("overlap", command)]:
        samples = []
        for _ in range(5):
            start = time.perf_counter()
            data = subprocess.check_output(args)
            samples.append((time.perf_counter() - start) * 1000)
            if args == command:
                rows = [json.loads(line) for line in data.splitlines()]
                if ([r["result"] for r in rows] != ["Wipe"] * 420 + ["Kill"] or
                        len({r["attempt_id"] for r in rows}) != 421 or
                        any(r["ambiguous"] or r["duration_ms"] != 15000 for r in rows)):
                    raise SystemExit("Unexpected result in overlapping raid logs")
        print(f"{label}: median of 5 launches including output {statistics.median(samples):.2f} ms")
    print(f"{first.stat().st_size + second.stat().st_size} bytes, 420 wipes, 1 kill")
    if sys.platform == "linux":
        # Measure the reviewer separately, without the Python process or a full pipe.
        peak = 0
        with subprocess.Popen(command, stdout=subprocess.DEVNULL) as child:
            while child.poll() is None:
                try:
                    for line in Path(f"/proc/{child.pid}/status").read_text().splitlines():
                        if line.startswith("VmHWM:"):
                            peak = max(peak, int(line.split()[1]))
                except (FileNotFoundError, ProcessLookupError):
                    break
                time.sleep(0.001)
            if child.wait():
                raise SystemExit("Memory sample failed")
        if peak:
            print(f"Linux sampled reviewer VmHWM: {peak} KiB")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--stress", action="store_true", help="use about 122 MiB of temporary disk")
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    with tempfile.TemporaryDirectory() as folder:
        first, second = Path(folder) / "first.txt", Path(folder) / "second.txt"
        lines = LOG.splitlines(keepends=True)
        first.write_bytes("".join(lines[:3]).encode())
        second.write_bytes("".join(lines[2:]).encode())
        print("Two files share the second pull. Expect a wipe, a kill, +19 and +20.", flush=True)
        subprocess.run([exe, first, "--also", second], check=True)
        if args.stress:
            stress(exe, first, second)


if __name__ == "__main__":
    main()
