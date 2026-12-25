# SPDX-License-Identifier: GPL-2.0-or-later
"""Refresh or reopen a private, offline RaidLens review workspace."""

import argparse
from contextlib import closing
from datetime import datetime, timezone
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import sqlite3
import stat
import subprocess
import sys
import tempfile


# Match the reviewer's Decoder prefilter. Source::consume ignores deaths.
# Keep full lines so the C++ parser, tracker and overlap rules stay authoritative.
# Change FORMAT when changing what we retain or how we split blocks.
FORMAT = b"RaidLens workspace 1"
BLOCK = 4 * 1024 * 1024
MAX_LINE = 4096
TOKENS = re.compile(rb"ENCOUNTER_|CHALLENGE_MODE_|ZONE_CHANGE,|COMBAT_LOG_VERSION,")
DB_NAME = "attempts.sqlite3"
APP_ID = b"RLW1"


def compact(prefix, block):
    # The last item has no LF. With a lookback longer than MAX_LINE, any
    # clipped first row without a preceding LF is too long to pass.
    window = prefix[prefix.rfind(b"\n") + 1:] + block
    data = bytearray()
    consumed = 0
    for token in TOKENS.finditer(window):
        if token.start() < consumed:
            continue
        end = window.find(b"\n", token.end())
        if end < 0:
            break
        start = window.rfind(b"\n", 0, token.start()) + 1
        if end - start <= MAX_LINE and token.end() - start <= 50:
            data.extend(window[start:end + 1])
        consumed = end + 1
    return bytes(data)


def open_cache(folder, refresh):
    path = folder / DB_NAME
    new = refresh and not folder.exists()
    if new:
        folder.mkdir(mode=0o700)
        path.touch(mode=0o600, exist_ok=False)
    else:
        # Never adopt an existing directory or follow a database link.
        for item in folder.iterdir():
            info = item.lstat()
            if (item.name not in (DB_NAME, DB_NAME + "-journal") or
                    not stat.S_ISREG(info.st_mode) or info.st_nlink != 1):
                raise ValueError("Choose a dedicated RaidLens workspace directory")
        if not path.is_file():
            raise ValueError("Missing workspace. Use --log with a new directory")
        with path.open("rb") as source:
            source.seek(68)  # SQLite application_id field, before any recovery
            if source.read(4) != APP_ID:
                raise ValueError("Unrecognized database. Choose a new directory")
    # Reopening after an abrupt exit can require SQLite journal recovery.
    db = sqlite3.connect(path.as_uri() + "?mode=rw", uri=True)
    try:
        db.execute("PRAGMA trusted_schema=OFF")
        if new:
            with db:
                db.execute("BEGIN")
                db.execute(f"PRAGMA application_id={int.from_bytes(APP_ID, 'big')}")
                db.execute("CREATE TABLE workspace (format BLOB, plan BLOB, digest BLOB)")
                db.execute("INSERT INTO workspace VALUES (?, NULL, NULL)", (FORMAT,))
                db.execute("CREATE TABLE blocks (id TEXT PRIMARY KEY, data BLOB, digest BLOB)")
        elif db.execute("SELECT format FROM workspace").fetchall() != [(FORMAT,)]:
            raise ValueError("Unknown workspace format. Choose a new directory")
        return db
    except BaseException:
        db.close()
        raise


def fingerprint(info):
    if not stat.S_ISREG(info.st_mode):
        raise ValueError("Select regular combat log files")
    return info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns


def index_file(db, path, expected, counts):
    ids = []
    with path.open("rb") as source:
        info = os.fstat(source.fileno())
        if fingerprint(info) != expected:
            raise ValueError("Input changed before import. Retry with stable logs")
        prefix = b""
        # Bound work even if a writer is appending faster than we can index.
        remaining = info.st_size
        while remaining:
            block = source.read(min(BLOCK, remaining))
            if not block:
                raise ValueError("Input shortened during import. Retry with stable logs")
            remaining -= len(block)
            # Only rows with their LF in this block belong to it. Including
            # the lookback in the key detects edits spanning a block boundary.
            hasher = sha256(FORMAT + len(prefix).to_bytes(2, "big") + prefix)
            hasher.update(block)
            key = hasher.hexdigest()
            ids.append(key)
            if db.execute("SELECT 1 FROM blocks WHERE id=?", (key,)).fetchone():
                counts[0] += 1
            else:
                data = compact(prefix, block)
                # Commit independently so interrupted imports retain finished work.
                with db:
                    db.execute("INSERT OR IGNORE INTO blocks VALUES (?, ?, ?)",
                               (key, data, sha256(key.encode() + data).digest()))
                counts[1] += 1
            prefix = block[-(MAX_LINE + 1):]
        if fingerprint(os.fstat(source.fileno())) != expected:
            raise ValueError("Input changed during import. Retry with stable logs")
    return ids


def previous_snapshot(db):
    plan, digest = db.execute("SELECT plan, digest FROM workspace").fetchone()
    if plan is None:
        raise ValueError("No complete import yet. Retry with --log")
    if sha256(plan).digest() != digest:
        raise ValueError("Damaged snapshot. Refresh with --log")
    return json.loads(plan)


def review(db, plan, exe, flags):
    with tempfile.TemporaryDirectory(prefix="raidlens-") as temp:
        command = [exe]
        for i, ids in enumerate(plan):
            # Never join fragments or tracker state across source files.
            path = Path(temp) / f"{i}.txt"
            with path.open("wb") as stream:
                for key in ids:
                    row = db.execute("SELECT data, digest FROM blocks WHERE id=?", (key,)).fetchone()
                    if not row or sha256(key.encode() + row[0]).digest() != row[1]:
                        raise ValueError("Missing or damaged block. Rebuild in a new directory")
                    stream.write(row[0])
            if i:
                command.append("--also")
            command.append(path.name)
        return subprocess.check_output(command + flags, cwd=temp)


def run(exe, folder, logs, flags):
    counts = [0, 0]
    before = []
    for path in logs:
        if path.is_relative_to(folder):
            raise ValueError("Keep original logs outside the workspace")
        before.append(fingerprint(path.stat()))
    with closing(open_cache(folder, bool(logs))) as db:
        if logs:
            plan = [index_file(db, path, mark, counts) for path, mark in zip(logs, before)]
        # Keep one consistent generation through the C++ review and publication.
        with db:
            db.execute("BEGIN IMMEDIATE" if logs else "BEGIN")
            if not logs:
                snapshot = previous_snapshot(db)
                plan = snapshot["sources"]
            report = review(db, plan, exe, flags)
            if logs:
                if before != [fingerprint(path.stat()) for path in logs]:
                    raise ValueError("Input changed during import. Retry with stable logs")
                imported = datetime.now(timezone.utc).strftime("%Y-%m-%d %H:%M:%S UTC")
                raw = json.dumps({"imported": imported, "sources": plan}).encode()
                db.execute("UPDATE workspace SET plan=?, digest=?", (raw, sha256(raw).digest()))
                db.execute("CREATE TEMP TABLE used (id TEXT PRIMARY KEY)")
                db.executemany("INSERT OR IGNORE INTO used VALUES (?)",
                               ((key,) for ids in plan for key in ids))
                db.execute("DELETE FROM blocks WHERE id NOT IN (SELECT id FROM used)")
    if logs:
        print(f"Blocks reused: {counts[0]}, new: {counts[1]}", file=sys.stderr)
    else:
        print(f"Saved review from {snapshot['imported']} ({len(plan)} logs). "
              "Originals not checked. Use --log to refresh.", file=sys.stderr)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("indexer", type=Path, help="compiled raidlens-index executable")
    parser.add_argument("folder", type=Path, help="dedicated workspace, initially a new directory")
    parser.add_argument("--log", type=Path, action="append", default=[],
                        help="repeat for the full selection, omit to reopen the last import")
    parser.add_argument("--search")
    parser.add_argument("--min-key", type=int)
    parser.add_argument("--jsonl", action="store_true")
    args = parser.parse_args()
    flags = ["--jsonl"] if args.jsonl else []
    if args.search is not None:
        flags.extend(["--search", args.search])
    if args.min_key is not None:
        flags.extend(["--min-key", str(args.min_key)])
    try:
        report = run(args.indexer.resolve(strict=True), args.folder.resolve(),
                     [path.resolve(strict=True) for path in args.log], flags)
        sys.stdout.buffer.write(report)
    except (OSError, ValueError, sqlite3.Error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Review failed: {error}\n")


if __name__ == "__main__":
    main()
