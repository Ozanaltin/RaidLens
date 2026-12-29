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

    def test_delayed_raid_end_after_repull_across_midnight(self):
        stale = '1/1/2027 00:00:00.000  ENCOUNTER_END,42,"Test, Boss",16,20,0,30000\n'
        pending = self.rows(WIPE + KILL + stale + stale)
        self.assertEqual([r["result"] for r in pending], ["Incomplete", "Incomplete"])
        self.assertIsNone(pending[1]["duration_ms"])
        expected = self.rows(WIPE + END + KILL + KILL_END)
        # The rotated copy lacks the previous start and ends mid-row.
        short = KILL + stale + KILL_END.rstrip()
        full = WIPE + END + KILL + stale + KILL_END
        self.assertEqual(self.combined(short, full), expected)
        self.assertEqual(self.combined(full, short), expected)

    def test_raid_clock_tolerance_and_bad_durations(self):
        for value in ("17001", "", "bad", "-1", "2147483648"):
            with self.subTest(value=value):
                wrong = END.replace("15000", value)
                self.assertEqual(self.rows(WIPE + wrong), self.rows(WIPE))
                self.assertEqual(self.rows(WIPE + wrong + END), self.rows(WIPE + END))
        for suffix, ms in [(",17000", 17000), (",14995", 14995), ("", 15000), (",0", 15000)]:
            row, = self.rows(WIPE + END.replace(",15000", suffix))
            self.assertEqual((row["result"], row["duration_ms"]), ("Wipe", ms))

    def test_nested_boss_during_key(self):
        boss = '1/1/2027 00:03:08.000  ENCOUNTER_START,66,"Nested",8,5,2813\n'
        self.assertEqual(self.rows(HIGH + boss + HIGH_END), self.rows(HIGH + HIGH_END))

    def test_exit_and_late_success(self):
        exit_row = '1/1/2027 00:04:01.000  ZONE_CHANGE,2694,"Outside",0\n'
        row = self.rows(HIGH + exit_row)[0]
        self.assertEqual(row["result"], "Left instance")
        self.assertIsNone(row["duration_ms"])
        self.assertEqual(self.rows(HIGH + exit_row + HIGH_END), self.rows(HIGH + HIGH_END))

    def test_late_success_cannot_finish_a_restarted_key(self):
        first = HIGH.replace("00:03:00", "00:00:00")
        leave = '1/1/2027 00:02:59.500  ZONE_CHANGE,2694,"Outside",0\n'
        prefix = first + leave + HIGH
        for at in ("00:03:00.000", "00:03:00.100", "00:03:20.000"):
            stale = HIGH_END.replace("00:04:08.000", at).replace("60000", "171550")
            untimed = stale.replace("2813", "587").replace("171550", "0")
            with self.subTest(at=at):
                pending = self.rows(prefix + stale + untimed)
                self.assertEqual([r["result"] for r in pending], ["Left instance", "Incomplete"])
                self.assertIsNone(pending[1]["duration_ms"])
                # A rotated copy may omit the entire previous run.
                good = HIGH_END.replace("60000", "90000")
                expected = self.rows(prefix + good)
                self.assertEqual(expected[1]["duration_ms"], 90000)
                self.assertEqual(self.combined(prefix + stale + good, HIGH + stale), expected)
                self.assertEqual(self.combined(HIGH + untimed, prefix + good), expected)

    def test_early_exit_cannot_be_overwritten_by_a_stale_success(self):
        leave = '1/1/2027 00:03:01.000  ZONE_CHANGE,2694,"Outside",0\n'
        stale = HIGH_END.replace("00:04:08.000", "00:03:02.000")
        self.assertEqual(self.rows(HIGH + leave + stale), self.rows(HIGH + leave))
        reset = stale.replace(",1,20,60000", ",0,20,0")
        self.assertEqual(self.rows(HIGH + reset)[0]["result"], "Ended")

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

    def combined(self, *sources, flags=()):
        paths = [self.log.with_name(f"part {i}.txt") for i in range(len(sources))]
        args = [self.exe, paths[0], "--jsonl", *flags]
        for i, (path, data) in enumerate(zip(paths, sources)):
            path.write_bytes(data.encode())
            if i:
                args.extend(["--also", path])
        output = subprocess.check_output(args)
        for path, data in zip(paths, sources):
            self.assertEqual(path.read_bytes(), data.encode())
        return [json.loads(row) for row in output.splitlines()]

    def test_rotation_and_overlapping_copies(self):
        expected = self.rows(LOG)
        first, second = WIPE + END + KILL, KILL + KILL_END + LOW + LOW_END + HIGH + HIGH_END
        self.assertEqual(self.combined(first, second, second), expected)
        self.assertEqual(self.combined(second, first), expected)
        self.assertEqual(self.combined(first, second, flags=("--min-key", "20")),
                         [expected[0], expected[1], expected[3]])
        self.assertEqual(len({row["attempt_id"] for row in expected}), 4)
        self.assertFalse(any(row["ambiguous"] for row in expected))
        partial = self.rows(KILL)[0]
        self.assertEqual(partial["attempt_id"], expected[1]["attempt_id"])
        self.assertEqual(self.rows(LOG, "--search", partial["attempt_id"]), [expected[1]])

    def test_never_join_an_orphan_end_or_partial_bytes_across_files(self):
        for parts in [(WIPE, END), (WIPE + END[:-5], END[-5:]), (HIGH, HIGH_END)]:
            row, = self.combined(*parts)
            self.assertEqual(row["result"], "Incomplete")
            self.assertIsNone(row["duration_ms"])
        self.assertEqual(self.combined(HIGH[:-4], HIGH[-4:] + HIGH_END), [])

    def test_conflicts_do_not_depend_on_input_order_or_majority(self):
        original = WIPE + END
        for other in [original.replace(",0,15000", ",1,15000"),
                      original.replace("15000", "16000"),
                      original.replace("Test, Boss", "Another Boss")]:
            row, = self.combined(original, other, original)
            self.assertEqual([row], self.combined(other, original, WIPE))
            self.assertTrue(row["ambiguous"])
            self.assertEqual(row["result"], "Conflict")
            self.assertIsNone(row["duration_ms"])

    def test_same_millisecond_is_not_an_identity(self):
        sources = [WIPE, WIPE.replace(",42,", ",43,"), WIPE.replace(",16,", ",15,"),
                   WIPE.replace("3004", "3005"),
                   HIGH.replace("1/1/2027 00:03:00", "12/31/2026 23:59:30")]
        rows = self.combined(*sources)
        self.assertEqual(len({row["attempt_id"] for row in rows}), len(sources))
        self.assertEqual(rows, self.combined(*reversed(sources)))
        self.assertTrue(all(row["ambiguous"] for row in rows))
        self.assertEqual(rows, self.rows("".join(sources) + END, "--search", "ambiguous"))
        filtered, = self.combined(HIGH, HIGH.replace(",20,", ",21,"),
                                  flags=("--min-key", "21"))
        self.assertTrue(filtered["ambiguous"])

    def test_provisional_exit_is_resolved_before_merging(self):
        exit_row = '1/1/2027 00:04:01.000  ZONE_CHANGE,2694,"Outside",0\n'
        self.assertEqual(self.combined(HIGH, HIGH + exit_row + HIGH_END),
                         self.rows(HIGH + HIGH_END))

    def test_weak_end_evidence_cannot_override_a_valid_copy(self):
        for start, bad, end in [
            (WIPE, END.split(",0,")[0] + "\n", END),
            (WIPE, END.replace(",0,", ",9,"), END),
            (HIGH, HIGH_END.replace("2813", "0"), HIGH_END),
            (HIGH, HIGH_END.replace(",20,", ",0,"), HIGH_END),
            (HIGH, HIGH_END.replace(",20,", ",bad,"), HIGH_END),
            (HIGH, HIGH_END.replace(",1,20,60000", ",0,0,0"), HIGH_END),
        ]:
            with self.subTest(bad=bad):
                self.assertEqual(self.rows(start + bad), self.rows(start))
                expected = self.rows(start + end)
                self.assertEqual(self.rows(start + bad + end), expected)
                self.assertEqual(self.combined(start + bad, start + end), expected)
        ended, = self.rows(HIGH + HIGH_END.replace(",1,20,60000", ",0,20,0"))
        self.assertEqual(ended["result"], "Ended")
        self.assertIsNone(ended["duration_ms"])

    def test_completion_without_duration_is_compatible_with_a_timed_copy(self):
        timed = HIGH + HIGH_END
        unknown = timed.replace(",60000,", ",0,")
        self.assertEqual(self.rows(unknown)[0]["result"], "Complete")
        self.assertEqual(self.combined(unknown, timed), self.rows(timed))
        self.assertEqual(self.combined(timed, unknown), self.rows(timed))

    def test_collision_is_local_to_one_pull_and_does_not_leak_into_repull(self):
        conflict = WIPE + WIPE.replace(",42,", ",43,") + END
        rows = self.rows(conflict + KILL + KILL_END)
        self.assertEqual([row["result"] for row in rows], ["Incomplete", "Incomplete", "Kill"])
        self.assertFalse(rows[-1]["ambiguous"])
        display = subprocess.check_output([self.exe, self.log, "--search", "ambiguous"])
        self.assertEqual(display.count(b"[ambiguous]"), 2)
        self.assertNotIn(b"Kill", display)

    def test_bad_secondary_input_produces_no_partial_report(self):
        self.log.write_bytes(LOG.encode())
        for args in [[], [str(self.log) + ".missing"]]:
            p = subprocess.run([self.exe, self.log, "--also", *args], capture_output=True)
            self.assertNotEqual(p.returncode, 0)
            self.assertEqual(p.stdout, b"")

    def test_errors(self):
        for args in ([self.log, "--min-key", "0"], [str(self.log) + ".missing"], []):
            p = subprocess.run([self.exe, *args], capture_output=True)
            self.assertNotEqual(p.returncode, 0)
            self.assertEqual(p.stdout, b"")


if __name__ == "__main__":
    unittest.main()
