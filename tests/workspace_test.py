# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline workspace tests. All logs, caches and executables are temporary."""

from contextlib import closing
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from run_portable import LOG

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "review"))
import workspace as ws

WIPE, END, KILL, KILL_END, LOW, LOW_END, HIGH, HIGH_END = LOG.encode().splitlines(True)
EXIT = b'1/1/2027 00:04:01.000  ZONE_CHANGE,2694,"Outside",0\n'
RESET = b'1/1/2027 00:03:01.000  COMBAT_LOG_VERSION,22\n'


class WorkspaceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = tempfile.TemporaryDirectory()
        cls.addClassCleanup(build.cleanup)
        cls.exe = Path(build.name).resolve() / ("index.exe" if os.name == "nt" else "index")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20",
                        str(ROOT / "review/index.cpp"), "-o", cls.exe], check=True)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name).resolve()
        self.folder = root / "private review #1"
        self.db = self.folder / ws.DB_NAME
        self.a, self.b = root / "a.txt", root / "b.txt"
        self.a.write_bytes(WIPE + END)

    def check(self, *paths, flags=(), fails=False):
        args = [sys.executable, ws.__file__, self.exe, self.folder, "--jsonl", *flags]
        for path in paths:
            args.extend(["--log", path])
        p = subprocess.run(args, capture_output=True)
        if fails:
            self.assertNotEqual(p.returncode, 0)
            self.assertEqual(p.stdout, b"")
        else:
            self.assertEqual(p.returncode, 0, p.stderr)
        return p

    def compare(self, *paths, flags=()):
        originals = [path.read_bytes() for path in paths]
        args = [self.exe, paths[0], "--jsonl", *flags]
        for path in paths[1:]:
            args.extend(["--also", path])
        direct = subprocess.check_output(args)
        result = self.check(*paths, flags=flags)
        self.assertEqual(result.stdout, direct)
        self.assertEqual(self.check(flags=flags).stdout, direct)
        self.assertEqual([path.read_bytes() for path in paths], originals)
        return result

    def test_reopen_without_originals_and_change_filters(self):
        self.a.write_bytes(LOG.encode())
        self.compare(self.a, flags=("--search", "wipe"))
        wanted = subprocess.check_output([self.exe, self.a, "--jsonl", "--min-key", "20"])
        self.a.unlink()
        reopened = self.check(flags=("--min-key", "20"))
        self.assertEqual(reopened.stdout, wanted)
        self.assertIn(b"Originals not checked", reopened.stderr)

    def test_replacement_truncation_and_edit_with_identical_mtime(self):
        self.compare(self.a)
        original = self.a.stat()
        self.a.write_bytes((WIPE + END).replace(b",0,15000", b",1,15000"))
        os.utime(self.a, ns=(original.st_atime_ns, original.st_mtime_ns))
        self.assertIn(b"Kill", self.compare(self.a).stdout)
        self.b.write_bytes(HIGH + HIGH_END)
        self.b.replace(self.a)
        self.compare(self.a)
        self.a.write_bytes(b"")
        self.assertEqual(self.compare(self.a).stdout, b"")
        self.a.write_bytes(HIGH + RESET + HIGH_END)
        self.assertIn(b"Log reset", self.compare(self.a).stdout)

    def test_rotation_partial_line_and_conflicting_copy(self):
        self.a.write_bytes(WIPE + END[:-1])
        self.b.write_bytes(END + HIGH + EXIT)
        self.compare(self.a, self.b)
        with self.b.open("ab") as file:
            file.write(HIGH_END)
        self.compare(self.b, self.a)
        self.b.write_bytes((WIPE + END).replace(b",0,15000", b",1,15000"))
        self.a.write_bytes(WIPE + END)
        self.assertIn(b"Conflict", self.compare(self.a, self.b).stdout)
        self.assertNotIn(b"Conflict", self.compare(self.b).stdout)

    def test_reuse_after_append_and_recheck_boundary_after_prefix_edit(self):
        first = WIPE + END + KILL[:-4]
        prefix = b"x" * (ws.BLOCK - len(first) - 1) + b"\n"
        self.a.write_bytes(prefix + first + KILL[-4:] + KILL_END[:-1])
        self.assertIn(b"Incomplete", self.compare(self.a).stdout)
        with self.a.open("ab") as file:
            file.write(b"\n")
        self.assertIn(b"reused: 1, new: 1", self.compare(self.a).stderr)
        self.a.write_bytes(prefix + WIPE + END + KILL.replace(b",42,", b",99,") + KILL_END)
        self.assertIn(b"Incomplete", self.compare(self.a).stdout)

    def test_only_new_complete_rows_once_even_across_oversize_lines(self):
        line = WIPE[:-1].ljust(ws.MAX_LINE, b" ") + b"\n"
        big = line[:-1] + b" \n"
        for tail in (b"", line, big, b"x" * 9000 + WIPE, b"\xef\xbb\xbf" + WIPE):
            for split in (0, 1, 16, len(tail) // 2, len(tail)):
                old, new = END + tail[:split], tail[split:] + HIGH + HIGH_END[:-1]
                data = ws.compact(b"", old) + ws.compact(old[-4097:], new)
                self.assertEqual(data, END + (tail if len(tail) <= 4097 else b"") + HIGH)

    def crash(self, setup):
        # Terminate a real child without Python cleanup or SQLite close.
        script = "import workspace as w, os\n" + setup + "\nw.main()"
        p = subprocess.run([sys.executable, "-c", script, self.exe, self.folder,
                            "--log", self.b], cwd=ROOT / "review", capture_output=True)
        self.assertEqual(p.returncode, 77, p.stderr)
        self.assertEqual(p.stdout, b"")

    def test_interrupted_import_reuses_committed_block(self):
        previous = self.compare(self.a).stdout
        self.b.write_bytes(b"x" * (ws.BLOCK - 1) + b"\n" + HIGH + HIGH_END)
        self.crash("""
original = w.compact
def stop(prefix, block):
    if prefix:
        os._exit(77)
    return original(prefix, block)
w.compact = stop
""")
        self.assertEqual(self.check().stdout, previous)
        self.assertIn(b"reused: 1, new: 1", self.compare(self.b).stderr)

    def test_interrupted_snapshot_swap_preserves_previous_review(self):
        previous = self.compare(self.a).stdout
        self.b.write_bytes(HIGH + HIGH_END)
        self.crash("""
original = w.open_cache
def crash_on_cleanup(*args):
    db = original(*args)
    def trace(sql):
        if sql.startswith("DELETE FROM blocks"):
            os._exit(77)
    db.set_trace_callback(trace)
    return db
w.open_cache = crash_on_cleanup
""")
        self.assertEqual(self.check().stdout, previous)
        self.compare(self.b)

    def test_change_during_review_and_bad_indexer_arguments_do_not_publish(self):
        previous = self.compare(self.a).stdout
        self.b.write_bytes(KILL)
        review = ws.review

        def appending(*args):
            result = review(*args)
            self.b.write_bytes(KILL + KILL_END)
            return result

        with patch.object(ws, "review", appending), self.assertRaisesRegex(ValueError, "changed"):
            ws.run(self.exe, self.folder, [self.b], [])
        self.check(self.b, flags=("--min-key", "1"), fails=True)
        self.assertEqual(self.check().stdout, previous)

    def test_corruption_is_not_reported_as_an_empty_log(self):
        self.compare(self.a)
        with closing(sqlite3.connect(self.db)) as db, db:
            db.execute("UPDATE blocks SET data=x''")
        self.check(fails=True)
        self.check(self.a, fails=True)

    def test_refuse_unowned_directory_and_input_alias(self):
        self.folder.mkdir()
        self.db.write_bytes(LOG.encode())
        self.check(self.a, fails=True)
        self.check(self.db, fails=True)
        self.assertEqual(self.db.read_bytes(), LOG.encode())
        self.assertEqual(self.a.read_bytes(), WIPE + END)


if __name__ == "__main__":
    unittest.main()
