# SPDX-License-Identifier: GPL-2.0-or-later
"""Export a saved RaidLens review as a self-contained private HTML file."""

import argparse
from contextlib import closing
import json
import os
from pathlib import Path
import secrets
import sqlite3
import subprocess

import workspace


def export(exe, folder, output, *, synthetic=False):
    folder = folder.resolve()
    if output.suffix.lower() != ".html" or output.parent.resolve().is_relative_to(folder):
        raise ValueError("Choose a new .html file outside the workspace")
    # Read the timestamp and the attempts in the same transaction, even during
    # a refresh. Do not include the cache plan, paths or raw log lines.
    with closing(workspace.open_cache(folder, False)) as db, db:
        db.execute("BEGIN")
        snapshot = workspace.previous_snapshot(db)
        sources = snapshot["sources"]
        report = workspace.review(db, sources, exe.resolve(strict=True), ["--jsonl"])

    # Bind manual marks to this particular export, even when two play
    # histories have identical timestamps and attempt IDs.
    data = {"review_id": secrets.token_hex(16), "imported": snapshot["imported"],
            "logs": len(sources), "demo": synthetic,
            "rows": [json.loads(line) for line in report.splitlines()]}
    # Prevent even a quoted encounter name from terminating the data element.
    payload = json.dumps(data, separators=(",", ":")).replace("<", r"\u003c")
    template = Path(__file__).with_name("viewer.html").read_text(encoding="utf-8")
    before, after = template.split("<!--SNAPSHOT-->")
    # Never replace existing files, including links, logs and previous exports.
    with open(output, "x", encoding="utf-8",
              opener=lambda path, flags: os.open(path, flags, 0o600)) as stream:
        stream.write(before + payload + after)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("indexer", type=Path)
    parser.add_argument("folder", type=Path, help="existing workspace with a completed import")
    parser.add_argument("output", type=Path, help="new private .html file outside the workspace")
    args = parser.parse_args()
    try:
        export(args.indexer, args.folder, args.output)
    except (OSError, ValueError, sqlite3.Error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Export failed: {error}\n")
    print("Open the HTML file in a browser. Keep personal reviews private.")


if __name__ == "__main__":
    main()
