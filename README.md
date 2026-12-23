# RaidLens

**Record World of Warcraft raid pulls and Mythic+ runs in OBS Studio.** Choose your raid difficulties and minimum key level. RaidLens watches the Retail combat log and asks OBS to save each qualifying encounter as its own video.

[Download the Windows beta v0.4.8](https://github.com/Ozanaltin/RaidLens/raw/3704382d3f0584cfe71a60ce0c372756f43eb2b0/RaidLens-0.4.8-win64.zip) · [Release notes](docs/releases/v0.4.8.md) · [User guide](docs/GUIDE.md) · [Report a bug](https://github.com/Ozanaltin/RaidLens/issues) · [☕ Buy me a coffee](https://buymeacoffee.com/ozanaltin)

![Orbit showing a Heroic raid pull and a Mythic+ run with recording times and saved counts](docs/orbit.png)

## Start here

**Windows x64 · OBS Studio 33 · WoW Retail · v0.4.8 beta**

Tested on OBS 33.0.3. The installer and plugin are unsigned. This build targets a standard Windows installation of OBS.

1. Download [RaidLens-0.4.8-win64.zip](https://github.com/Ozanaltin/RaidLens/raw/3704382d3f0584cfe71a60ce0c372756f43eb2b0/RaidLens-0.4.8-win64.zip). If the download does not start, open the [file on GitHub](https://github.com/Ozanaltin/RaidLens/blob/3704382d3f0584cfe71a60ce0c372756f43eb2b0/RaidLens-0.4.8-win64.zip) and click **Download raw file**. GitHub’s automatic source archives require a build.
2. Exit OBS, including its tray icon. Extract the whole ZIP and run **Install.cmd**. This preserves existing rules. A fresh installation starts with automation off and **Preview only** on.
3. Open **Docks → RaidLens** in OBS. With automation off, click **Test raid** or **Test key** to try Orbit without recording. Click the card to return to [settings](docs/default.png).
4. Enable advanced combat logging in WoW. Start logging with `/combatlog` if your logging addon has not started it. Check the combat log folder and recording filters in the dock.
5. Start with standard MKV recording and file splitting off. Clear **Preview only**, turn RaidLens **On** and leave the OBS recording control idle. After your first pull, check **Attempt history → Play recording** for video and sound.

To undo installation, close OBS and run **Rollback.cmd** from the same release. For the optional Heroic preset and backup locations, see the [guide](docs/GUIDE.md).

<details>
<summary>Verify the Windows download</summary>

Run `Get-FileHash .\RaidLens-0.4.8-win64.zip -Algorithm SHA256` from the download folder in PowerShell. The expected SHA-256 is

`5dde114bb7922c44a1cc3c811499f636eecd3ee160e0efd18609a7a77dd0473d`

</details>

## Updates

Install v0.4.8 manually once if you have an older version. After that, RaidLens checks GitHub once a day when OBS is idle. Use **Check updates** to check now, or turn off **Daily checks** in the dock. When a new build appears, choose **Download** to save the verified Windows ZIP to Downloads. Close OBS, extract the ZIP and run **Install.cmd**. RaidLens never runs the installer automatically.

## Streaming and recording

RaidLens uses OBS recording controls. It never starts or stops your stream. It has no rolling video buffer, so the opening frames depend on when WoW writes the start event and OBS starts recording.

If your priority is reducing encoder load while streaming, select **Use stream encoder** in OBS recording settings where available. Check **Video encoder** in the dock while both outputs are active. **Shared encoder** means OBS is reusing the primary video encoder. The recording inherits the stream’s video quality. This indicator does not measure FPS or GPU usage.

- Bind **Toggle RaidLens** under **Settings → Hotkeys** to switch automation between pulls.
- Choose which audio sources to record or use your normal OBS mix. An optional chat cover affects the whole scene, including the stream.
- Keep the OBS original, copy it to a custom folder or export a replay to Archon. **Attempt history → Convert to Archon** checks previously tracked MKVs before remuxing eligible videos.

## Compatibility and privacy

Archon export is experimental. It needs a supported encounter, enough combat log data and a valid replay folder. Refresh Archon after **Replay ready**. A local replay can appear without a Warcraft Logs match, particularly for Mythic+ runs. You can attach an exact fight link manually in RaidLens.

Settings, history and report links stay on your PC. RaidLens does not upload logs or collect payment details. Remove names, private links and personal paths before sharing diagnostics.

## Support RaidLens

RaidLens is free and open source. If it helped you review a pull or a key, a coffee helps me spend more time testing new encounters and keeping the plugin working across OBS and WoW updates.

[![Buy me a coffee](docs/coffee.svg)](https://buymeacoffee.com/ozanaltin)

You can also [help with testing and feedback](SUPPORT.md).

[Build instructions and tests](docs/TESTING.md) · [GPL-2.0-or-later](LICENSE.txt) · [LLVM notices](LLVM-LICENSE.txt)

RaidLens is an independent community project. It is unaffiliated with Blizzard Entertainment, OBS Studio, Archon and Warcraft Logs.
