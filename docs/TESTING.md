# Building and testing RaidLens

## Build on Windows x64

Install an LLVM-MinGW C++20 compiler with the Clang integrated assembler, Python 3 and OBS Studio 33 x64. Run the following from the project root in PowerShell.

```powershell
.\build.ps1 -ObsBin 'C:\Program Files\obs-studio\bin\64bit' -Package
```

Pass `-Compiler` with the full path to your LLVM-MinGW clang++.exe if needed. A build without `-ObsBin` runs only the six standalone checks. Use the full suite for a release. The build writes to `build` and `dist`. It never installs the plugin or starts a public stream.

### Local history startup check

The OBS dock reads `attempts-v1.txt` before its first paint. Increasing
timestamps skip duplicate searches. For repeated or older timestamps
the reader builds a temporary index of accepted attempts. A duplicate
keeps the first row's result and clip paths. Different encounter IDs
or difficulties can share a timestamp. A zero ID or difficulty retains
the previous wildcard lookup, which can still be slow on damaged files.

To test this step alone on Windows, use PowerShell from the project root
with LLVM-MinGW on PATH. This mode runs without OBS or real recordings.
Use a new temporary directory so existing builds stay intact.

```powershell
$work = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
clang++ --target=x86_64-w64-mingw32 -std=c++20 -static -O2 -D_WIN32_WINNT=0x0A00 tests/history_load.cpp -o "$work\history_load.exe" -lgdiplus -lgdi32 -lole32 -lshell32 -luuid -lcomctl32 -luser32 -lwinhttp -lbcrypt
if ($LASTEXITCODE) { throw "History test build failed" }
& "$work\history_load.exe"
```

Expect three PASS lines for recording identity, path reuse and history reads,
then five timings for 421 through 40,000 synthetic attempts. The test
generates a temporary history with one pull per minute and a kill every
421 pulls. Each median covers seven fresh ledgers reading the same file,
including ordering and counts. Compare builds on the same machine.
These warm reads exclude fixture generation, process launch and OBS.

For actual startup timing, keep automation off and compare the same
isolated portable OBS profile and synthetic history across builds. Keep
the dock visible. Use the OBS log timestamps for launch, the RaidLens
dock load message and the first "Dock content painted" message. Record
whether the window responds to input. Test cold and warm launches separately.

### Attempts with the same start time

The history check above creates raids and keys that share a millisecond
with an older row. It checks outcomes, pull numbers, late video callbacks,
a key exit followed by success, conflicting files and replay after reload.
Only a fresh history row can accept a new recording. Live matches require
the start, encounter ID and difficulty (or key level), plus the recorded
encounter or dungeon name. A repeated identity already on disk keeps its
previous result and paths, even when incomplete. A new file can remain
unlinked. Check the OBS output folder if the dock warns about a match.

To check playback on Windows, use an isolated portable OBS profile with
automation off and no live logs. Record two short, visibly different test
clips, then exit OBS. In the disposable profile only, create a new
`attempts-v1.txt` beside the RaidLens settings. Use these two synthetic rows,
replacing both copies of each placeholder with the corresponding local clip path using
forward slashes. Do not replace an existing history file.

```text
1800000000000 1800000015000 42 16 0 0 0 "Test Boss" "Test" "" 0 "" "" "RAID_CLIP_PATH" "RAID_CLIP_PATH"
1800000000000 1800000068000 -20 8 1 0 0 "Dungeon" "Test" "" 0 "" "" "KEY_CLIP_PATH" "KEY_CLIP_PATH"
```

Reopen OBS. In **Attempt history → Encounter & session**, select each
entry and use **Play recording**. Expect a Mythic wipe with the raid clip
and a completed +20 with the key clip. Repeat after restarting OBS.

### Reused recording paths

Use unique output names in OBS and leave overwriting off. If a completed
recording uses another attempt's path, RaidLens leaves the new clip
unlinked. The older attempt keeps its paths and result, but playback skips
the suspect path even after restart. A separate, unshared copy can still
play. The history check uses two temporary placeholder files to exercise
both path fields, delayed callbacks and a save and reload.

To test the menu without overwriting footage, repeat the two-row check
above in a **new disposable profile**. Use the same local path for all
four placeholders, varying capitalization and slash direction between
rows. Double backslashes in quoted paths. Both menus should disable
playback and show **Recording path reused**. Exit OBS and change only the
last field of the raid row to a second, distinct clip. Reopen OBS.
The raid should play that second clip. The key should remain blocked.

The dock compares path spellings locally, including case, separators and
dot segments. It cannot detect hard links, junctions, short-name aliases
or files replaced outside a confirmed stop. For live collisions the older
row gains an optional trailing `reused=` mask (1 for video, 2 for original,
3 for both) in `attempts-v1.txt`. Old builds ignore and can drop this
warning on save. Pre-existing duplicate paths are checked at selection
time, so historical saved counts may still include them. No clip is
renamed, moved or deleted by these checks.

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

### Manual recording during a stop

The portable suite simulates a manual start during audio setup, a change
of output before a stop or retry, and OBS going idle for one poll while
the stopped callback is delayed. Once idle is observed, a later recording
must never receive the old stop retry. A continuously active, unchanged
output still gets at most three stop requests, six seconds apart.

On Windows, build as above and use isolated portable OBS with streaming
off, a test scene, default audio, OBS output only, MKV with unique names
and file splitting off. Enable Mythic raids, disable preview and set the
stop delay to zero. Watch an empty temporary `WoWCombatLog-A.txt`. Give
each row a fresh local timestamp, two spaces before the event and a newline.

1. Append `ENCOUNTER_START,42,"Test Boss",16,20,3004`. After five seconds
   append `ENCOUNTER_END,42,"Test Boss",16,20,0,5000`.
2. As soon as OBS permits, start a manual recording. Append another start
   and end five seconds apart. Wait 20 seconds. Verify the manual recording
   continues, then stop it yourself. Check neither pull links to that file.
3. Repeat the pull without manual intervention. Verify one automatic
   recording starts and stops, and play the corresponding history entry.

RaidLens releases control if it detects a file change or cannot recheck
a previously known path at stop time. This can leave a split recording
running. Check OBS and stop it manually if needed. A replacement can still
be indistinguishable if OBS never supplies a path or reuses one without
an observed idle gap or stop notification. The manual check cannot force
callback timing. Verify the originals before linking clips.

### Unconfirmed recording starts

RaidLens needs to see OBS recording **before eight seconds** have elapsed
from the start request. This uses the monotonic clock, including time
inside the OBS call. If the first active poll is at or after the deadline,
RaidLens leaves the output alone. It cancels local setup, drops any queued
pull and does not link a video. A new pull can request recording again
when OBS is idle. Log history and the encounter timer continue independently.

The portable tests simulate first observations at 7,999, 8,000 and 8,125 ms,
including a queued key, a stopped notification and recovery. They also
simulate a slow dock pulse. The deadline cannot identify a manual start
inside the eight-second window or distinguish an old request that first
takes effect during a later one.

For a Windows check, use the isolated portable OBS setup above.

1. With a working output, append the Mythic start and wipe from the
   manual recording check. Verify one playable clip.
2. In the disposable profile only, select a nonexistent output folder
   if OBS permits it. Append a fresh start. Dismiss any error and wait
   ten seconds. If OBS stays idle without sending a stopped event,
   expect a timeout warning. An immediate stop event can end the request
   earlier. Check that the new history row has no video.
3. Restore the working folder. Start a manual recording, append the
   wipe and wait ten seconds. Confirm the recording continues and the
   row stays unlinked. Stop it manually and repeat step 1 with fresh
   timestamps to check recovery.

A genuine slow start can leave OBS recording after the warning. Inspect
OBS and stop the recording manually if needed. Keep the original file.
The Windows exercise cannot force the precise timeout or callback order.

### Stop notifications between pulls

The portable tests inject duplicate notifications during cleanup of the
first clip, setup of the next clip, the start request and the final
output check before a stop or retry. A notification already pending at
the last pre-start activity check cannot finish the next pull. If OBS
is recording at that check, RaidLens cancels the start.

For a Windows check, use the portable OBS setup above. Start a Mythic
pull and append a second start for the same boss ten seconds later,
without ending the first. Confirm that OBS starts a new recording.
Five seconds into that recording append the wipe row from step 1 above
with a fresh timestamp. Verify two separate clips in history, with the
wipe only on the second. Repeat with a manual stop and immediate manual
restart during the second pull. The wipe must leave manual output alone.

A stop notice first received after the final activity check has no clip
identifier. If OBS is still active, RaidLens gives up control and warns
you to check OBS. This can leave an automatic recording running. Inspect
the file before linking it and stop OBS recording manually if needed.
The final check and the OBS command are separate calls. The Windows
exercise cannot force a specific callback order.

### Same-boss repull during an OBS stop

Once another pull starts, the older clip keeps its known result or
stays unresolved. An end received after the repull cannot fill in a
missing result for the older clip, even if the end has an older stamp.
An exit stamped before the repull cannot cancel its queued recording.
If the new pull finishes before OBS is ready, expect no separate video
for it. Check the result in history and verify footage before linking it.

The portable engine test checks the actual result passed to the simulated
recorder's completion callback. For a Windows check, build as above and
use isolated portable OBS with a test scene, streaming and preview off,
Mythic raids enabled, OBS output only and a five-second stop delay.
Watch an empty temporary `WoWCombatLog-A.txt`. Use fresh local timestamps,
two spaces before each event and a newline after every row.

1. Append `ENCOUNTER_START,42,"Test Boss",16,20,3004`. Wait until OBS
   is recording. Leave this first pull without an end.
2. After ten seconds, append the same start with a new timestamp and
   `ENCOUNTER_END,42,"Test Boss",16,20,1,100` twice in one write.
   Timestamp both ends 100 ms after the second start. Verify one clip
   on the first row with no kill, and a kill without a clip on the second.
3. Repeat with fresh timestamps. In the batch with the second start,
   replace both ends with `ZONE_CHANGE,2694,"Outside",0` stamped one
   millisecond **before** that start. Wait for a second recording.
   After five seconds append a fresh `ENCOUNTER_END,42,"Test Boss",16,20,0,5000`.
   Verify the second clip stops after the delay and only its row shows a wipe.

### Delayed raid result after a repull

Use the portable OBS setup above with the live timer enabled. Start the
same Mythic boss twice, ten seconds apart, without ending the first pull.

1. In the same write as the second start, append
   `ENCOUNTER_END,42,"Test Boss",16,20,0,10000` stamped 100 ms after
   that start. Repeat this end after OBS starts the second recording.
2. Six seconds into the repull, check that the timer and recording
   are still running. Neither history row should show a wipe.
3. At eleven seconds append `ENCOUNTER_END,42,"Test Boss",16,20,1,11000`.
   Verify a stop five seconds later. Check the second clip includes the
   kill and only the second history row shows it. The offline index
   should show `Incomplete` followed by `Kill` with 11,000 ms.

RaidLens ignores a raid result whose duration exceeds the interval
between log timestamps by more than two seconds. This allowance for
clock differences is a heuristic. A larger clock jump may leave a real
result unresolved and the recording running. A short or untimed stale
result can still fit. Verify footage before linking either attempt.

### Same-dungeon restart

A matching reset with zero result, level and elapsed time normally ends
a live key. If the preceding start was in the same dungeon and had no
matching key end, that reset could belong to either run. This includes
filtered keys and runs where a zone exit stopped the video. RaidLens
ignores these resets, including repeats. It also ignores a level-zero
reset at the exact start timestamp. A genuine abandon with only this
evidence can keep recording until a level-specific end, instance exit,
manual stop or another stop condition. The offline reviewer continues
to require a matching level for every key end.

On Windows, build as above. Use isolated portable OBS with streaming
off, preview and Live timer on, Mythic+ enabled, minimum +20 and a
five-second stop delay. Watch an empty temporary `WoWCombatLog-A.txt`.
Append each row with a fresh local timestamp, two spaces and a newline.

1. Append `CHALLENGE_MODE_START,"Test",2813,587,19`, then
   `ZONE_CHANGE,2694,"Outside",0`. The +19 should skip recording.
2. Append `CHALLENGE_MODE_START,"Test",2813,587,20`, then
   `CHALLENGE_MODE_END,2813,0,0,0` twice. After ten seconds the +20
   should still be active, with no result in local history.
3. At 68 seconds from the +20 start, append
   `CHALLENGE_MODE_END,587,1,20,60000`. Check for a one-minute result
   and a preview stop after five seconds.
4. Start another +20 and repeat the zero-level reset a second later.
   Since the previous key completed, this reset should end the preview.
   Repeat with preview off in a test scene and verify both +20 clips.

### Delayed success after a restart

When consecutive keys share a dungeon and level, a late or duplicate
success can match both. The live watcher ignores successes stamped
within the first 20 seconds of the new key, including both endpoints.
This reuses the late-result window for instance exits. It applies even
if the previous run already has a result. A penalty can make the
official time longer than the recording, so comparing those durations
would reject some valid completions.

Use the same portable OBS setup and fresh timestamps as above.

1. Start a +20 with `CHALLENGE_MODE_START,"Test",2813,587,20`. After
   68 seconds append `ZONE_CHANGE,2694,"Outside",0`.
2. Start another identical +20 immediately. One second later append
   `CHALLENGE_MODE_END,2813,1,20,60000` twice. At ten seconds check
   that the preview and timer are still running and the new history
   row has no result.
3. At 68 seconds into the new key append
   `CHALLENGE_MODE_END,587,1,20,90000`. Verify a 90-second official
   time and one stop after the five-second delay. With preview off,
   check the second clip includes the last seconds of the new run.

This is a bounded safeguard. The watcher remembers the preceding start
only while running. A later success outside the window can still be
ambiguous. Check the footage before linking either attempt.

### Duplicate starts after rotation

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
4. Test a wipe, kill, early keystone exit and timed completion. With third-party exports off, compare each local video's first and last seconds with the corresponding attempt in RaidLens history.

These checks do not establish a performance gain. Keep the original videos.
