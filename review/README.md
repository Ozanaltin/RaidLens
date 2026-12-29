# RaidLens offline attempt index

Search one or more Retail WoW combat logs from a terminal without opening OBS.
The reviewer uses the plugin's decoder and encounter tracker. It reads the
selected files locally and prints a summary per pull or key. It never writes
to the logs, starts a recording or sends data to a service.

## Try the offline demo

From the repository root on Linux with a C++20 compiler and Python 3.9+:

```sh
work=$(mktemp -d)
c++ -std=c++20 -O2 review/index.cpp -o "$work/raidlens-index"
python3 tests/review_demo.py "$work/raidlens-index" --viewer "$work/demo.html"
python3 tests/review_test.py
python3 tests/workspace_test.py
python3 tests/viewer_test.py
python3 tests/run_portable.py
```

For Windows, use PowerShell with LLVM-MinGW and Python 3.9+ on PATH.
The Windows build and demo still need verification.

```powershell
$work = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
clang++ -std=c++20 -O2 review/index.cpp -o "$work\raidlens-index.exe"
python tests/review_demo.py "$work\raidlens-index.exe" --viewer "$work\demo.html"
Start-Process "$work\demo.html"
$env:CXX = "clang++"
python tests/workspace_test.py
python tests/viewer_test.py
```

Open the generated `demo.html` in a local browser with JavaScript enabled.
Search for `wipe`, clear the filters, then choose Mythic+ and set the minimum
to 20. Only the +20 should remain. Select a supported local video to try
marking and jumping. The demo supplies synthetic attempts, without footage.
Use a new filename each time. No web server or internet connection is needed.

The demo generates two temporary logs that share the second pull. Expect
four rows in time order, a wipe, a kill across midnight, a +19 and a +20.
The workspace demo compares the JSONL from import, refresh and reopening
after moving both temporary logs with a direct scan. Use `--workspace` instead
of `--viewer PATH` to skip the HTML export, or omit both for the C++ tool.
The viewer tests use Node.js 18+ if available for simulated controls and
video timing. They check saving and restoring with real Web Crypto and
synthetic bytes. They do not exercise an actual browser or decoder.
Append `--stress` to the demo command for a larger synthetic check. It uses
about 122 MiB of temporary disk and checks 421 pulls with 64 repeated across
files. It reports median elapsed time for five empty and five full launches,
including output capture. On Linux it also samples the reviewer's memory
high-water mark in a separate run. With either workspace option it also times one
initial import and five launches each for refresh and reopen. The Python
memory samples exclude the C++ child. Short peaks may be missed. Repeated filler
and recently written files make this a warm synthetic test.

## Review selected logs

Substitute your own paths. Keep output from personal logs private.

```sh
"$work/raidlens-index" "older.txt" --also "newer.txt" --search wipe
"$work/raidlens-index" "older.txt" --also "newer.txt" --search mythic+ --min-key 20 --jsonl
"$work/raidlens-index" "older.txt" --also "newer.txt" --search ambiguous
```

- Repeat `--also LOG` for more files. Each file must be chronological. File
  order does not matter. If any file cannot be read, no report is printed.
- `--search TEXT` matches a date, encounter, difficulty, key level, outcome,
  ambiguity marker or full attempt ID. Text search folds ASCII case.
  `--min-key 20` hides lower keys and keeps all raid pulls.
- `--jsonl` prints one JSON object per line. For a raid, `id` is the encounter
  ID and `level` is zero. For a key, `id` is the challenge ID and `level` is the
  keystone level. The separate `attempt_id` combines the local start time
  to milliseconds, kind, difficulty, ID, map and level. It stays the same
  when a file moves or the pull finishes.
- Raid duration uses the logged duration or the matching timestamp difference.
  Completed keys use the official duration, including penalties when present.
  A null duration means the tool could not establish it.

## Save, resume and reopen a review

Use Python 3.9+ with SQLite and the compiled indexer. Choose a new private
folder outside the source tree and your log directory. For example, on Linux:

```sh
python3 review/workspace.py "$work/raidlens-index" "$HOME/RaidLensReview" --log older.txt --log newer.txt
python3 review/workspace.py "$work/raidlens-index" "$HOME/RaidLensReview" --search wipe
```

In PowerShell after the Windows build:

```powershell
python review/workspace.py "$work\raidlens-index.exe" "$HOME\RaidLensReview" --log older.txt --log newer.txt
python review/workspace.py "$work\raidlens-index.exe" "$HOME\RaidLensReview" --min-key 20 --jsonl
```

- **Refresh or retry.** Include the full selection with one `--log` per file.
  A successful refresh replaces the selection. Include rotated logs to keep
  their history. Use stable files. If a file changes during import, retry
  after writing stops. An interrupted refresh leaves the previous snapshot
  available. Retry with the same folder to reuse completed blocks.
- **Reopen.** Omit all `--log` arguments to search the last successful import,
  even with the originals offline. Check the import time on stderr. New log
  events will only appear after a refresh. Filters affect the report only.
- **Keep it private.** The SQLite database contains unencrypted candidate
  event lines, including names and times. Partial imports can leave blocks
  until the next successful refresh. Use only your own trusted workspace.
  The tool replays compact files in a temporary directory. An abrupt process
  exit can leave temporary files. Preserve original logs separately. For a
  damaged cache, import the originals into a fresh folder.

Refresh reads and hashes every input in 4 MiB blocks, including a short
lookback for split lines. Identical blocks reuse saved event lines. This
detects same-size edits even with unchanged timestamps, at the cost of
reading every byte. For a one-off scan, use the direct C++ command.
The wrapper keeps files separate, calls the same C++ reviewer and swaps
the snapshot in a SQLite transaction only after the reviewer succeeds.
The cache skips death rows because the current reviewer ignores them.

## Browse a saved snapshot and review video

After a successful import, export to a **new** private file outside the
workspace and repository. The original combat logs can be offline.

```sh
python3 review/viewer.py "$work/raidlens-index" "$HOME/RaidLensReview" "$work/review.html"
```

Or in PowerShell:

```powershell
python review/viewer.py "$work\raidlens-index.exe" "$HOME\RaidLensReview" "$work\review.html"
Start-Process "$work\review.html"
```

- The page contains names, times, IDs and results. Keep it private. Check the
  UTC import timestamp before reviewing. After refreshing the workspace,
  export a new page. Old pages never update.
- Search by words, date, ID or result and narrow by difficulty and outcome.
  Minimum key leaves raids visible. The timeline groups starts by local date
  in pages of 50. Prev and Next step through the filtered attempts.
- Choose one recording using the file picker. Preview it, pause at a verified
  start and select **Mark start here**. Repeat for other attempts in that
  recording. Selecting a different attempt pauses the video. **Jump to start**
  seeks only to a position you marked for the selected row. Move or remove
  incorrect marks. Ambiguous rows allow preview only.
- The page never modifies footage. Video support depends on the browser
  and codecs. Check picture, audio and seek position with a disposable
  test video before using real footage. An official key duration can
  include penalties and is never used as a playback offset.

### Resume manual marks

1. Use a finished recording. After marking starts, choose **Prepare marks**,
   wait for the recording check, then click **Download marks**. Keep the
   JSON file private with the original HTML and recording. Preparing alone
   saves nothing. Moving or removing a mark invalidates the download link.
   Closing the page or changing the video clears marks from memory.
2. Open that same HTML again and choose the recording. Before adding marks,
   choose **Restore marks** and select your saved JSON. Renaming or moving
   the files is fine. Each new HTML export has a separate identity, even
   if you export the same workspace twice. To start over with an empty set,
   unload and choose the recording again.
3. Select **Marked only** to narrow the current filters. Use **Next** and
   **Jump to start** to check the positions. Restoring never seeks or plays
   automatically. A mismatch rejects the entire set. Recheck your three
   files if restoration fails.

Both operations read the whole video locally in 4 MiB slices. Large recordings
can take time. **Cancel** leaves current marks intact. Switching files also
cancels pending work. If the browser lacks Web Crypto on local pages, manual
marks still work for the session. JSON files are limited to 1 MiB.

The JSON stores an export identifier, byte count, row numbers, positions in
seconds and a checksum. The checksum covers the export, positions, attempt
IDs and ordered video blocks. It detects accidental changes and same-name
substitutions. It cannot authenticate whoever made the marks or confirm that
they chose the correct pull. Only load your own trusted files.

## How to interpret gaps and overlaps

A file boundary clears the decoder and tracker. An end in another file alone
cannot finish a pull. A copy containing both the start and end can fill in an
incomplete result. The reviewer ignores end rows without a 0 or 1 result.
Key ends also need a positive matching map or challenge ID and matching level.
A level-zero reset may belong to a previous key, so the attempt can remain
incomplete. A zone exit alone does not prove an abandon.

A delayed wipe or kill can arrive after another pull of the same boss.
The reviewer ignores a raid end if its duration exceeds the time since the
start by more than two seconds, even in copies missing the previous pull.
It ignores the entire end row when a duration field is empty, invalid or
too large to parse. Missing or zero durations use log timestamps. A short
or untimed stale end can still fit. Check footage before marking. Reopen a saved
workspace with the new indexer and export a fresh HTML file to apply
this check. Existing snapshots and their marks stay unchanged.

A rotated file can start with a new key and a delayed success from the
previous run. The reviewer ignores successes through 20 seconds after
every key start, even when a file omits the previous key. This also
protects early exits. The live watcher applies this guard to consecutive
keys with the same dungeon and level. Later successes can still be
ambiguous. Check the footage before marking a start.

Different starts in the same millisecond stay separate and are marked
`[ambiguous]` (`ambiguous: true` in JSON). If they occur together in one file,
the reviewer stops assigning ends until the next distinct start time.
Copies with the same ID but conflicting names, outcomes or known durations
show `Conflict` with no duration. An untimed success is compatible with a timed
success. Filtering cannot clear an ambiguity.

Use UTF-8 logs from one play history in the computer's local time zone.
Identical start fields can still coincide across different players or repeated
wall-clock hours. Never assign a video using this ID alone. Out-of-order starts
and unterminated tails are skipped. Refresh after writing completes. The C++
reviewer scans its inputs in 128 KiB blocks and stores a summary per attempt
in memory. Automatic video matching is still pending.
