# RaidLens user guide

[Quick start](../README.md) · [Test notes](TESTING.md)

## Convert past OBS recordings to Archon

1. Open **Docks > RaidLens > Attempt history > Convert to Archon**. This scans MKV originals tracked by RaidLens. You can also click an individual attempt and choose **Convert to Archon...** for just that pull. Scanning never converts videos.
2. Check the destination and the list. Select one or more **Ready** rows and click **Convert selected**, or click **Convert all eligible**. Confirm the number, destination and estimated extra disk space. This works with automation off and does not start OBS recording.
3. Wait for the saved count, then refresh Archon's Videos page. The converter creates an individual MP4 and metadata.json for each replay. It copies compressed audio and video through the OBS remuxer without encoding them again. Matching a fight on Warcraft Logs is a separate step controlled by Archon.

The converter uses your Archon folder even when new recordings use a custom folder. To pin a folder, choose **Use Archon** and browse to the correct warcraft-live folder. Select **Scan all recordings** after changing folders or restoring old logs.

**Needs review** means that a check failed. Click a row to see why. Keep the original OBS MKV, its creation time, and the advanced WoW combat log. Checks include the encounter start and outcome or dungeon exit, roster, point-of-view player, recording time and video properties. Missing ends are left unclassified. This release handles tracked OBS MKVs with H.264, HEVC or AV1 video and a supported RaidLens encounter mapping. It does not import untracked files.

**Cancel** stops the batch and removes its unfinished staging files. Completed replays remain available. Conversion pauses during a detected encounter or active OBS recording, and resumes afterward. Live combat detection requires Live timer or recording automation. Existing replays and original MKVs stay in place. The converter uses the original file creation time for replay alignment, so the first frame can differ slightly from the game event. If the replay folder already exists, check it before retrying.

## Switching between custom folders and Archon

Switching to **Use Archon** starts automatic folder detection if enabled. RaidLens now uses the detected folder even when a pull begins before detection finishes. If the file closes first, RaidLens checks again in the export worker. A failed lookup keeps your OBS recording and reports the missing folder. You can pin the correct folder by clicking the path row and selecting the actual warcraft-live folder.

The destination applies to new recordings. **Custom folder** saves regular video files. Selecting **Use Archon** later does not convert those recordings. An Archon replay needs its own MP4 and metadata.json. Wait for **Replay ready** before refreshing Archon. The OBS log identifies the selected destination and records decisions to save only the original. Leave other automatic video recorders disabled for the same encounters when RaidLens is recording.

## Install and try Orbit

![Orbit showing a sample Heroic raid and a Mythic+ run](orbit.png)

1. Exit OBS, extract the ZIP and run **Install.cmd** to preserve your current recording rules. Reopen OBS and check for **0.4.8** in **Docks > RaidLens**. On a fresh install, automation starts off with **Preview only** selected.
2. With automation off, click **Test raid** or **Test key**. These demos show sample times and counts without recording a video. Click the card to see the controls. Press **Esc** with the dock focused to switch back from the main controls.
3. For a real recording, select your rules, clear **Preview only**, enable RaidLens and turn on WoW combat logging. Leave the OBS recording control idle. Orbit appears automatically on a qualifying pull or key.

The **Support RaidLens** button below the encoder status opens the project’s support page on GitHub in your browser. You can use all features without clicking it.

Use **Rollback.cmd** with OBS closed to restore the previous plugin and settings. **Install-Heroic-Test.cmd** changes recording rules for a dedicated test.

## Check for updates

From v0.4.8 onward, **Daily checks** is on by default. After a short startup delay, RaidLens checks GitHub if at least 24 hours have passed since the last successful check. It waits while streaming, recording, handling a pull or exporting. The request contains no combat logs, history or OBS settings. Turn **Daily checks** off to use **Check updates** manually.

When a new version appears, choose **Download**. RaidLens checks the release again and verifies the ZIP against the published SHA-256 before saving it to Downloads. This checks file integrity. The Windows binaries are unsigned. **Open Downloads** shows the folder. Close OBS, extract the whole ZIP and run **Install.cmd**. Your settings carry over. RaidLens never launches the installer itself.

If a check or download fails, retry while idle or use the [GitHub releases page](https://github.com/Ozanaltin/RaidLens/releases). Pick the Windows ZIP linked in the release notes. Versions before v0.4.8 need this manual upgrade once.

## Toggle RaidLens with a hotkey

1. In **Settings → Hotkeys**, search for **RaidLens**. Click the field beside **Toggle RaidLens** and press your preferred key or combination. Use **+** to add another binding.
2. Click **Apply**, then **OK**. Check the dock’s **On / Off** switch while testing the shortcut between pulls.

The shortcut starts unassigned. OBS stores bindings per profile. You can use the shortcut even when the dock is hidden. Each press changes the same automation switch as a click in the dock. Holding the key does not repeat the action.

Turning automation on waits for the next eligible pull or key. It keeps your filters, **Preview only** and **Live timer** settings. Turning it off during a RaidLens recording requests an immediate stop and cancels queued starts. Wait for OBS to finish stopping before switching it back on. Manual recordings and streaming continue.

## Key completion

WoW can report a successful Mythic+ completion just after a dungeon exit. RaidLens uses the corrected result and game duration when available for encounter data. Orbit always measures recording time.

The exit still requests an immediate stop. RaidLens accepts a correction until OBS finalizes the recording, for at most 20 seconds after the exit. Timer-only and filtered attempts use the same 20-second limit. A correction must identify the same dungeon and key level. A new pull or key, re-entry into the dungeon or a log reset closes that window. RaidLens leaves published replays untouched.

## Key exits

When a running Mythic+ key leaves the dungeon for a different identified map before WoW supplies a result, RaidLens now uses the exit time for the local replay. The attempt is saved as a non-kill and Archon can show it as a wipe. This describes the recorded segment. A temporary exit can split a run, and a later return does not resume the recording. A logged successful end takes precedence when available before the stop. Log resets, timer limits and unknown locations alone never create a result. Archon export outcomes now appear in the OBS log.

## Heroic test

1. Finish any stream, recording or export. Exit OBS, including its system tray icon. Extract the entire ZIP.
2. Run **Install-Heroic-Test.cmd**. Alternatively open **RaidLens-Setup.exe** and type **H**. This installs the dock and arms recording for Heroic raids only. It turns Live timer on and Preview only and Mythic+ off. It keeps existing log paths, export settings, minimum key level and stop delay. Setup never starts OBS or goes live.
3. Reopen OBS. In **Docks > RaidLens**, check version **0.4.8**, the **On** switch, **Heroic** and the log path. Check the Archon destination if you use it. Keep WoWOBSAutoClip closed. Let only one app record raid video. You can keep Archon live log uploads enabled.
4. Choose **Audio & cover** before the first pull. The default is your existing OBS audio and no new cover. If you want to hide chat, position and lock the cover before starting your stream. Check every scene that shows the game.
5. Start WoW combat logging before pulling the boss. Use advanced combat logging for replay metadata. Start your stream normally. Leave the OBS recording control idle for RaidLens. The **Test raid** and **Test key** demos show sample encounters and are available with automation off. A real logged pull is required for automatic recording.
6. After the first wipe or kill, wait for the stop delay and export, then open **Attempt history**. Click the pull and use **Play recording**. Check the opening, sound and chat placement. A link appears when Archon matches the fight, or you can add it manually.

For your ordinary rules, **Install.cmd** keeps existing settings during the initial upgrade. On a fresh install this choice starts with automation off and Preview only on. After the test, select your usual difficulties and Mythic+ rules again in the dock. Reinstalling over the Heroic preset preserves that preset.

## Audio & cover

![Scene selection, two audio sources and a cover switch](audio.png)

**Custom audio is optional.** Pick the WoW scene and turn off **Use OBS default audio**. Select the individual sources you want recorded, for example **Wow** and **Discord**. Leave music, nested alerts, global desktop audio and the microphone unchecked unless you also want those. Desktop Audio can already contain music or Discord. RaidLens cannot separate sounds inside one source.

Selections are stored by scene and scene collection. New sources start unchecked. The selected mix stays fixed during the pull. Switching scenes can silence an inactive selected source. OBS still controls mute, volume, push-to-talk and monitoring. Watch for **Muted**, **Inactive**, **Unavailable** or **No signal** before testing. Adjust the mix between recordings.

Use Advanced output, Standard recording, a single recording audio track, MKV, no file splitting and an inactive replay buffer for the tested custom configuration. RaidLens temporarily routes the selected inputs to a mix outside the stream and VOD tracks. A missing selection or a track conflict can prevent the automatic recording. Check the dock for the reason, then correct it or turn **Use OBS default audio** back on. This feature uses audio mixing and audio encoding, without requesting another video encoder. Avoid changing track assignments mid-pull. If OBS crashes during a custom recording, check Advanced Audio Properties before the next session.

**Stream and recording** adds or shows the **RaidLens Chat Cover** group on the selected scene. In the OBS preview, move and resize the whole group over the chat box, keep it above the game capture, then select **Lock position**. The group contains an opaque background and a branded image. The background remains if the image is missing. Each scene has its own placement. The cover affects everything using that scene, including manual recording and streaming when RaidLens automation is off. The game window is unchanged. Hide the group using the same switch or the eye in OBS Sources. It uses the existing scene compositor.

## Warcraft Logs

![Example history with a pending match and seven matched pulls](history.png)

**Current report** uses the active Archon uploader when available or a confirmed match on the latest pull within 90 minutes. **Last pull** uses the most recent completed attempt. In **Attempt history**, choose **Encounter & session**, then click a row to open its log, copy its fixed link, play the local video or paste a link. Use **Refresh Archon matches** after a late upload.

Keep **Live timer** on to retain attempts that were skipped by the recording filters. History groups a character and realm, encounter and difficulty together across report changes and midnight. A gap over 90 minutes begins a new session. Results, phase and remaining health depend on the available data. Pull numbers count attempts within the session. The report's fight ID can differ.

With **Use Archon** selected, RaidLens reads local replay metadata for confirmed matches. A pending or conflicting match stays unlinked. To resolve it, open the exact fight in Warcraft Logs and copy its HTTPS URL with a numeric fight ID, then click the attempt and choose **Paste fight link from clipboard**. A URL ending in fight=last changes over time and is rejected. Confirm the chosen fight yourself when pasting. Access to private reports still requires the appropriate account in your browser. RaidLens stores links locally and never uploads logs, reads browser credentials or changes existing replays.

## Choose what to record

| Dock control | What it does | First launch |
| --- | --- | --- |
| On / Off | Enables recording automation. Switching off requests a stop for a recording started by RaidLens. | Off |
| Live timer | Shows the current raid or key independently of recording filters. | On |
| Preview only | Shows which pull or run would be recorded. Sends no recording commands. | On |
| LFR, Normal, Heroic, Mythic | Select any combination. Each pull gets its own recording, including wipes. | Mythic only |
| Mythic+ | Records a qualifying key as one run across bosses and wipes. | Off |
| Minimum key level | Include this level and every higher key. Old maximums are ignored. | +20 |
| Video destination | Choose a custom folder or Use Archon. | OBS default |
| Video encoder | Displays the current state without changing your encoder. | Idle when both outputs are off |
| Stop delay | Keeps 0-15 extra seconds after a matched end. | 5 seconds |
| Combat log folder | Select the folder containing WoWCombatLog-*.txt files. | Standard Retail Logs folder |

## Following a real encounter

**Raid.** Orbit shows the boss name, difficulty and current session pull number at the start of the attempt. The saved count covers that boss and difficulty across sessions. A pull tracked without recording can advance the pull number without changing the saved count.

**Mythic+.** Orbit shows the dungeon name and key level. The clock continues through dungeon bosses. The saved count combines all key levels under the same dungeon name.

**Recording time.** REC starts at 00:00 once OBS confirms a RaidLens recording. The dial advances once a second, freezes during pauses and includes the stop delay. Dungeon countdowns, time limits and death penalties do not affect it. Leave **Live timer** on to follow encounters that recording filters skip. OFF, PREVIEW and STARTING show --:--. A separate recorder and manual OBS recordings do not start this clock.

**Saved recordings.** A saved wipe or kill counts once after OBS finishes the file. The current attempt joins the total on the next view after saving. Original and exported files share one entry, even if Warcraft Logs never matches the replay. Counts come from RaidLens history. Moving or deleting a video outside OBS does not change the historical total. Orbit uses cached counts and artwork and does not scan video folders on each tick.

**Playback.** New history entries retain the OBS original path alongside the export path. **Play recording** can use the original if the export is missing. If neither video is available, the menu shows **Recording file missing**. Existing entries and manual links remain readable. Older entries that only stored the export path cannot recover the original path automatically.

Click the card to open the controls without stopping the recording. Press **Esc** with the main controls focused to return to Orbit. The next encounter restores Orbit automatically.

## Choosing a video destination

**Custom folder** keeps the recording format and filename from OBS. Click the path row and browse to a local folder, or press Ctrl+L in the Windows picker, paste its path, press Enter and choose Select Folder. Reset to OBS turns off extra copies. A destination identical to the original folder uses the original file.

**Use Archon** looks for the configured Retail folder in recent Archon App video logs. Check the displayed path. It should end in `warcraft-live`. Automatic detection runs again on OBS startup when enabled. Use **Auto-detect** to refresh after changing Archon settings. To override, click the path row and choose the parent recording folder or its `warcraft-live` subfolder. A manual selection stays pinned until you choose Auto-detect. If necessary the plugin creates the Retail subfolder during export. The selected parent must already exist.

**Keep free space for both files.** OBS writes the original as usual. A background worker then copies it to the custom folder or uses OBS to remux the video and audio into an MP4 without encoding them again. It stages the MP4 with version 2 metadata, then publishes the completed folder. It skips existing names and keeps the OBS original even on success. Wait for export to finish before closing OBS. Closing the app can cancel pending jobs.

### Matching an Archon replay

1. Enable advanced combat logging in WoW and make sure your usual logging app uploads the corresponding encounter. RaidLens does not upload or edit reports.
2. Assign each activity to one recorder. For example, keep Archon recording +20 and above, disable Mythic+ in RaidLens and select the desired raid difficulty in RaidLens. Disable Archon's own raid recording for that setup. Keep log uploads enabled.
3. After the dock reports **Replay ready**, refresh the videos in Archon. The server match, map and player actions depend on Archon finding an eligible log. Unmatched videos may have no map.

This experimental export targets **The Venomous Abyss** and the eight mapped **Midnight Season 2** dungeons. It depends on Archon's observed local file layout and can break after an update. Keep the OBS original for unknown zones, missing end events, missing character data and split files. Use Custom folder for unsupported content. Do not point OBS's own recording path into a replay subfolder.

## Reading the encoder indicator

Shared encoder means the active stream and recording use the same primary OBS video encoder object. The recording inherits the stream's video quality. Dedicated encoder means separate objects, even when both use NVENC. It does not measure GPU load. Other states are Idle, Streaming only, Recording only and Unknown. Multi-track streaming can have additional encoders. This plugin leaves the encoder settings to the user.

## What stays separate

- RaidLens uses OBS's current recording format, encoder, filename settings and output directory. It issues no streaming commands, never switches your active scene and requires no WebSocket password or external launcher.
- Only recordings started by RaidLens are eligible for export. Use standard OBS recording with automatic file splitting disabled. Test with MKV first. If OBS reports a different final file path, RaidLens skips the export.
- The dock checks for the known WoWOBSAutoClip helper and watcher mutexes before each live start. If it finds either, it skips the recording. Preview remains available. Other recorders such as Archon can still capture the same content independently.
- An existing OBS recording is skipped. If you manually stop a RaidLens recording, the plugin releases control. Avoid starting other recording automation at the same instant.
- Settings persist per Windows account in `%APPDATA%\obs-studio\plugin_config\raidlens\settings.ini`, including the switch and preview mode. Hiding the dock leaves the selected mode running. Use the top switch to turn automation off. Mode and folder changes are locked during an active pull.

## If an end event is missing

RaidLens stops on a matching raid or dungeon end. A new pull, instance exit, log replacement or reset can cut the delay short. Seven minutes without any new log data also triggers a stop. The final time limits are 30 minutes for a raid pull and three hours for a dungeon. A missing event with ongoing combat data can leave a recording active until another stop condition occurs. Check OBS if its stop is unconfirmed.

WoW writes combat events in batches. Recording begins after the start line arrives. There is no pre-roll. The plugin ignores starts more than 30 seconds away from the Windows clock. This build targets modern Retail timestamped logs with a four-digit year. Use a local drive and the same Windows time zone as the game.

## Backup, rollback and support

Setup saves the prior DLL, locale and settings in a dated folder under %APPDATA%\obs-studio\plugin_config\raidlens\Backups. For a rollback, exit OBS and run **Rollback.cmd** from the same package. This restores the previous plugin and settings. Any cover groups remain in the OBS scene collection. Hide or remove them in Sources if desired. Attempt history and scene audio choices stay in attempts-v1.txt and mix-v1.txt in the plugin configuration directory. These may contain character names, local paths and private report links. Keep them private.

If a panel looks wrong, hide and reopen the dock. For diagnostics, collect the [RaidLens] lines from the current OBS log and a screenshot with private data removed. See [test notes](TESTING.md) for details. The ZIP includes a SHA-256 manifest, source under GPL-2.0-or-later and license notices. OBS and Qt come from the host installation.
