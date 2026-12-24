# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline regression tests for the RaidLens attempt index (Python 3, C++20)."""

import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from run_portable import LOG

ROOT = Path(__file__).resolve().parents[1]
WIPE, END, KILL, KILL_END, LOW, LOW_END, HIGH, HIGH_END = LOG.splitlines(keepends=True)


class ReviewTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.exe = Path(temp.name) / "raidlens-index"
        cls.log = Path(temp.name) / "synthetic log.txt"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall",
                        "-Wextra", "-Wno-missing-field-initializers",
                        str(ROOT / "review/index.cpp"), "-o", str(cls.exe)], check=True)

    def rows(self, text, *flags):
        data = text.encode()
        self.log.write_bytes(data)
        output = subprocess.check_output([self.exe, self.log, "--jsonl", *flags])
        self.assertEqual(self.log.read_bytes(), data)
        return [json.loads(row) for row in output.splitlines()]

    def test_midnight(self):
        rows = self.rows(LOG)
        self.assertEqual([r["result"] for r in rows], ["Wipe", "Kill", "In time", "In time"])
        self.assertEqual([r["duration_ms"] for r in rows], [15000, 11000, 60000, 60000])
        self.assertEqual(rows[1]["start_local"], "2026-12-31 23:59:59.500")

    def test_filters(self):
        rows = self.rows(LOG, "--min-key", "20")
        self.assertEqual([r["level"] for r in rows], [0, 0, 20])
        self.assertEqual(len(self.rows(LOG, "--search", "mYthic+20")), 1)
        self.assertEqual(len(self.rows(LOG, "--search", "2027-01-01")), 2)
        self.assertEqual(self.rows(LOG, "--search", "missing"), [])
        display = subprocess.check_output([self.exe, self.log, "--search", "wipe"])
        self.assertIn(b"Test, Boss  Wipe", display)
        self.assertNotIn(b"Kill", display)

    def test_replayed_and_duplicate_rows(self):
        self.assertEqual(self.rows(WIPE + WIPE + END + LOG + LOG), self.rows(LOG))

    def test_unterminated_tail(self):
        rows = self.rows(WIPE + END.rstrip())
        self.assertEqual(rows[0]["result"], "Incomplete")
        self.assertIsNone(rows[0]["duration_ms"])
        self.assertEqual(self.rows(WIPE.rstrip()), [])

    def test_repull_without_end_and_unrelated_end(self):
        rows = self.rows(WIPE + END.replace(",42,", ",99,") + KILL + KILL_END)
        self.assertEqual([r["result"] for r in rows], ["Incomplete", "Kill"])

    def test_nested_boss_during_key(self):
        boss = '1/1/2027 00:03:08.000  ENCOUNTER_START,66,"Nested",8,5,2813\n'
        self.assertEqual(self.rows(HIGH + boss + HIGH_END), self.rows(HIGH + HIGH_END))

    def test_exit_and_late_success(self):
        exit_row = '1/1/2027 00:04:01.000  ZONE_CHANGE,2694,"Outside",0\n'
        row = self.rows(HIGH + exit_row)[0]
        self.assertEqual(row["result"], "Left instance")
        self.assertIsNone(row["duration_ms"])
        self.assertEqual(self.rows(HIGH + exit_row + HIGH_END), self.rows(HIGH + HIGH_END))

    def test_reset(self):
        reset = "1/1/2027 00:03:01.000  COMBAT_LOG_VERSION,22\n"
        row = self.rows(HIGH + reset + HIGH_END)[0]
        self.assertEqual(row["result"], "Log reset")
        self.assertIsNone(row["duration_ms"])

    def test_chunk_boundary_and_names(self):
        prefix = "x" * (128 * 1024 - 32) + "\n"
        start = WIPE.replace("Test, Boss", 'Boss, ""X"" & Öz\t').replace("\n", "\r\n")
        row = self.rows(prefix + start + END)[0]
        self.assertEqual(row["name"], 'Boss, "X" & Öz\t')
        self.assertEqual(row["result"], "Wipe")

    def test_errors(self):
        for args in ([self.log, "--min-key", "0"], [str(self.log) + ".missing"], []):
            p = subprocess.run([self.exe, *args], capture_output=True)
            self.assertNotEqual(p.returncode, 0)
            self.assertEqual(p.stdout, b"")


if __name__ == "__main__":
    unittest.main()
