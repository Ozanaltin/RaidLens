# RaidLens offline attempt index

Search a Retail WoW combat log from a terminal without opening OBS. This early
review tool reads one file and prints one summary per pull or key. It shares
the plugin's decoder and encounter tracker. It never writes to the input,
starts a recording or sends data to a service.

## Quick start

From the repository root on Linux with a C++20 compiler and Python 3, try the
bundled synthetic fixture first. The commands below create a temporary folder.

```sh
work=$(mktemp -d)
c++ -std=c++20 -O2 review/index.cpp -o "$work/raidlens-index"
python3 -c 'import sys; sys.path.insert(0,"tests"); from run_portable import LOG; print(LOG,end="")' > "$work/sample.txt"
"$work/raidlens-index" "$work/sample.txt"
"$work/raidlens-index" "$work/sample.txt" --search "mythic+20" --jsonl
python3 tests/review_test.py
python3 tests/run_portable.py
```

The sample has a wipe, a kill that crosses midnight, a +19 and a +20. The
second command returns just the +20. For a real log, replace the sample path
with the quoted path to your log. Avoid sharing output from personal logs.

For a Windows development build, try the following in PowerShell with
LLVM-MinGW on PATH. This target still needs a Windows smoke test.

```powershell
clang++ -std=c++20 -O2 review/index.cpp -o raidlens-index.exe
.\raidlens-index.exe '.\WoWCombatLog.txt' --search wipe
```

## Reading the results

- Use `--search TEXT` to match a date, encounter, difficulty, key level or
  outcome. Search matches substrings and folds ASCII case. `--min-key 20`
  hides lower keys and keeps all raid pulls. Combine it with `--search mythic+`
  to see only qualifying keys.
- Use `--jsonl` to emit one JSON object per line. Start times use local wall
  time. For a raid, `id` is the encounter ID and `level` is zero. For a key,
  `id` is the challenge ID and `level` is the keystone level.
- Raid duration uses the logged duration or the matching timestamp difference.
  Completed keys use the official duration, including penalties when present.
  A null duration means the tool could not establish it. An exit or log reset
  does not prove a wipe. An unfinished pull remains incomplete.

## Limits of this first version

Use one chronological UTF-8 log from the same timezone as the computer reading
it. Duplicate starts are identified by local start time to the millisecond.
Clock changes, interleaved files and distinct attempts with the same start time
can make that ambiguous. The tool skips out-of-order starts and the last line
if it lacks a newline. Rerun it after the log finishes writing. Each run scans
the full file in 128 KiB blocks and stores a summary per attempt in memory.
There is no persistent index or matching to video yet.
