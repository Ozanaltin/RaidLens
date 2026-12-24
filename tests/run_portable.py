# SPDX-License-Identifier: GPL-2.0-or-later
"""Run RaidLens core tests on Linux without OBS. Use python3 tests/run_portable.py.

Requires a C++20 compiler (CXX, default c++). build.ps1 remains the Windows
plugin test suite. Only synthetic data and a simulated recorder are used here.
"""

import os
from pathlib import Path
import subprocess
import tempfile


TESTS = Path(__file__).resolve().parent
# One wipe and a successful repull across midnight, then keys on either
# side of the default +20 threshold. Each key includes an eight-second
# countdown before the one-minute run. Commas test quoted name parsing.
LOG = '''12/31/2026 23:59:30.000  ENCOUNTER_START,42,"Test, Boss",16,20,3004
12/31/2026 23:59:45.000  ENCOUNTER_END,42,"Test, Boss",16,20,0,15000
12/31/2026 23:59:59.500  ENCOUNTER_START,42,"Test, Boss",16,20,3004
1/1/2027 00:00:10.500  ENCOUNTER_END,42,"Test, Boss",16,20,1,11000
1/1/2027 00:01:00.000  CHALLENGE_MODE_START,"Test Dungeon",2813,587,19,[10,9]
1/1/2027 00:02:08.000  CHALLENGE_MODE_END,2813,1,19,60000,0
1/1/2027 00:03:00.000  CHALLENGE_MODE_START,"Test Dungeon",2813,587,20,[10,9]
1/1/2027 00:04:08.000  CHALLENGE_MODE_END,2813,1,20,60000,0
'''


def check(work, suite, expected):
    # Reuse the actual test entry point, including its replay path.
    source = work / f"{suite}.cpp"
    source.write_text(f'''#include "{suite}_tests.cpp"
int main() {{
    wchar_t name[] = L"{suite}", log[] = L"synthetic.log";
    wchar_t *args[] = {{name, log, nullptr}};
    return wmain(2, args);
}}
''', encoding="utf-8")
    binary = work / suite
    subprocess.run([
        os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra",
        "-Wno-missing-field-initializers", "-UNDEBUG", "-I", str(TESTS),
        str(source), "-o", str(binary),
    ], cwd=work, check=True)
    result = subprocess.run([str(binary)], cwd=work, text=True,
                            stdout=subprocess.PIPE, check=True)
    print(result.stdout, end="")
    for fragment in expected:
        if fragment not in result.stdout:
            raise SystemExit(f"{suite} replay missing expected result: {fragment}")


def main():
    with tempfile.TemporaryDirectory(prefix="raidlens-") as folder:
        work = Path(folder)
        (work / "synthetic.log").write_bytes(LOG.replace("\n", "\r\n").encode())
        check(work, "engine", [
            "raid starts 2 [LFR 0, N 0, H 0, M 2] ends 2",
            "key starts 2 ends 2, simulated starts 3 stops 3",
            "matched 3, exit 0, reset 0, silence 0",
        ])
        check(work, "timer", [
            "+19, 0 deaths, +0s, estimate 60.000s, official 60.000s",
            "+20, 0 deaths, +0s, estimate 60.000s, official 60.000s",
            "raid starts 2, results 2, key starts 2, completions 2",
        ])


if __name__ == "__main__":
    main()
