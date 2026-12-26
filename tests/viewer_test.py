# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise private HTML export. Optional Node checks simulate the browser."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from run_portable import LOG

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "review"))
import viewer
import workspace


class ViewerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = tempfile.TemporaryDirectory()
        cls.addClassCleanup(build.cleanup)
        cls.exe = Path(build.name).resolve() / ("index.exe" if os.name == "nt" else "index")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20",
                        ROOT / "review/index.cpp", "-o", cls.exe], check=True)

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name).resolve()
        self.log = root / "private input.txt"
        self.cache = root / "private cache"
        self.out = root / "offline review.html"

    def save(self, data):
        self.log.write_bytes(data.encode())
        report = workspace.run(self.exe, self.cache, [self.log], ["--jsonl"])
        self.log.unlink()  # only the generated fixture
        return [json.loads(line) for line in report.splitlines()]

    def read(self):
        text = self.out.read_text(encoding="utf-8")
        payload = text.split('id="data">', 1)[1].split("</script>", 1)[0]
        return json.loads(payload)

    def test_offline_cli_and_untrusted_names(self):
        name = "</script><img src=x onerror=alert(1)> Öz"
        expected = self.save(LOG.replace("Test, Boss", name))
        subprocess.run([sys.executable, viewer.__file__, self.exe, self.cache, self.out], check=True)
        data = self.read()
        self.assertEqual(data["rows"], expected)
        self.assertEqual(data["rows"][0]["name"], name)
        self.assertEqual(data["logs"], 1)
        self.assertTrue(data["imported"].endswith(" UTC"))
        self.assertFalse(data["demo"])
        text = self.out.read_text(encoding="utf-8")
        for private in (name, str(self.cache), self.log.name, "ENCOUNTER_START", "CHALLENGE_MODE_END"):
            self.assertNotIn(private, text)
        if os.name == "posix":
            self.assertEqual(self.out.stat().st_mode & 0o077, 0)

    def test_refuse_overwrites_or_files_inside_cache(self):
        self.save(LOG)
        self.out.write_bytes(b"original")
        with self.assertRaises(FileExistsError):
            viewer.export(self.exe, self.cache, self.out)
        self.assertEqual(self.out.read_bytes(), b"original")
        for path in (self.cache / "bad.html", self.out.with_suffix(".txt")):
            with self.assertRaises(ValueError):
                viewer.export(self.exe, self.cache, path)
            self.assertFalse(path.exists())

    def test_no_output_on_missing_snapshot_or_failed_review(self):
        with self.assertRaises(FileNotFoundError):
            viewer.export(self.exe, self.cache, self.out)
        self.save(LOG)
        with self.assertRaises(FileNotFoundError):
            viewer.export(self.log, self.cache, self.out)
        self.assertFalse(self.out.exists())

    def test_reexport_is_a_separate_review(self):
        self.save(LOG)
        viewer.export(self.exe, self.cache, self.out)
        first = self.read()
        self.out = self.out.with_name("another.html")
        viewer.export(self.exe, self.cache, self.out)
        second = self.read()
        self.assertEqual(first["rows"], second["rows"])
        self.assertRegex(first["review_id"], r"^[0-9a-f]{32}$")
        self.assertNotEqual(first["review_id"], second["review_id"])

    def test_empty_snapshot(self):
        self.save("")
        viewer.export(self.exe, self.cache, self.out)
        self.assertEqual(self.read()["rows"], [])

    @unittest.skipUnless(shutil.which("node"), "Node required for simulated UI checks")
    def test_timeline_and_manual_marks(self):
        # A pair of simultaneous starts straddling the page boundary.
        start = LOG.splitlines(keepends=True)[0]
        extra = "".join(start.replace("23:59:30", f"23:58:{i:02}") for i in range(50))
        extra += start.replace("23:59:30", "23:58:49").replace(",42,", ",43,")
        expected = self.save(extra + LOG)
        viewer.export(self.exe, self.cache, self.out)
        self.assertEqual(self.read()["rows"], expected)
        subprocess.run(["node", ROOT / "tests/viewer_ui.js"], check=True,
                       input=json.dumps(self.read()).encode())


if __name__ == "__main__":
    unittest.main()
