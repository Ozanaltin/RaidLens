# Building and testing RaidLens

## Build on Windows x64

Install an LLVM-MinGW C++20 compiler with the Clang integrated assembler, Python 3 and OBS Studio 33 x64. Run the following from the project root in PowerShell.

```powershell
.\build.ps1 -ObsBin 'C:\Program Files\obs-studio\bin\64bit' -Package
```

Pass `-Compiler` with the full path to your LLVM-MinGW clang++.exe if needed. A build without `-ObsBin` runs only the six standalone checks. Use the full suite for a release. The build writes to `build` and `dist`. It never installs the plugin or starts a public stream.

## Portable recording checks

From the repository root on Linux, run `python3 tests/run_portable.py` with
a C++20 compiler. The recorder is simulated. Invalid or unrelated end rows
must leave the timer running, preserve a queued start and never trigger a
stop. A subsequent valid end must still honor the configured stop delay.

During one session, the recorder, timer and local history each remember
the latest raid or key start they saw. The portable tests simulate a log
rotation by sending the watcher's reset event and replaying the same start
within 30 seconds. The reset still closes the original segment. A repeat
must not start another recording, even after a manual stop. A newer start
for the same encounter must work. This check assumes chronological logs
and does not persist across process restarts.

For a Windows check, build the development branch as above. In preview
mode, verify a +20 completion, an early exit and a same-dungeon restart.
A matching explicit reset (result, level and elapsed time all zero) still
ends the live segment. A delayed reset can belong to the previous key.
The offline reviewer leaves that result unresolved without stronger evidence.

To verify duplicate handling, use an isolated portable OBS installation,
a test scene and a temporary log folder. Keep streaming off. Create an
empty `WoWCombatLog-A.txt`, enable Mythic raid recording with preview off
and wait until RaidLens is watching it.

1. Append the following line with the current local date and time and
   a final newline. Stop the resulting recording manually.

   ```text
   12/10/2026 22:06:12.486  ENCOUNTER_START,42,"Test Boss",16,20,3004
   ```

2. Within 30 seconds of the start, copy A to `WoWCombatLog-B.txt` in the
   same folder. Wait until RaidLens sees B. OBS should stay idle.
3. Append the same encounter to B with a fresh timestamp. Verify one
   new recording. End it with a fresh timestamp followed by two spaces
   and `ENCOUNTER_END,42,"Test Boss",16,20,0,5000` after five seconds.
4. After the recording stops, replay that second start unchanged in B
   followed by a new end with result 1. Verify the wipe remains in local
   history and no third recording starts.

## Windows beta 0.4.8

All thirteen checks passed with OBS Studio 33.0.3 on Windows x64. They cover parsing, filters, end events, timers, Orbit, dock controls, hotkeys, Qt layout, replay conversion, export, history, native OBS integration and runtime symbols. The Qt test checked 66 dock layouts. The support control used a fake browser to check the exact URL, keyboard and mouse input, key repeat suppression and failure handling without sending any payment or recording command.

Updater tests use a simulated GitHub response to exercise version checks, malformed data, the daily schedule, cancellation, download verification and existing files. They run offline.

A separate portable OBS run used synthetic combat events. A Normal pull and a +19 key were skipped. One Heroic pull and two +20 keys produced three MKVs and three playable replay exports. Encounter results, rosters, times and key levels agreed with local history. OBS reported one allocation at shutdown, also seen in an earlier control run without the plugin.

## Before relying on it in a raid

1. In preview mode, verify that the correct combat log and encounter appear. Check which other recorders are active.
2. Make a short test recording, then verify its first and last seconds, length, audio sources and scene cover.
3. If streaming, check the dock encoder status while both outputs run. Verify the recording and stream quality separately.
4. Test a wipe, kill, early keystone exit and timed completion. If using Archon, inspect both the local replay and any server match.

The tests do not establish a performance gain or guarantee third-party server matching. Keep the original videos.
