# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a distributable zip from a fixed list. No install step or user data."""
import hashlib
from pathlib import Path
import struct
import zipfile

root = Path(__file__).resolve().parent
version = "RaidLens-0.4.8-win64"
files = {k: k for k in (
    "README.md", "LICENSE.txt", "LLVM-LICENSE.txt", "build.ps1", "package.py",
    "Install-Heroic-Test.cmd", "Install.cmd", "Rollback.cmd", "src/setup.cpp", "src/updates.hpp", "tests/update_tests.cpp",
    "src/converter.hpp", "src/mkv.hpp", "tests/converter_tests.cpp", "src/bridge.hpp", "src/hotkey.hpp", "src/cover.hpp", "src/studio.hpp", "src/history.hpp", "src/pages.inc", "src/orbit.inc", "src/orbit_art.hpp", "tests/orbit_tests.cpp",
    "tests/history_tests.cpp", "tests/hotkey_tests.cpp", "tests/core_tests.cpp", "tests/resolve.cpp", "tests/key_exit_tests.cpp",
    "src/adapter.hpp", "src/exporter.hpp", "src/metadata.hpp", "src/frontend.hpp", "src/dock.hpp", "src/engine.hpp", "src/encounter.hpp", "src/plugin.cpp", "src/watcher.hpp",
    "tests/dock_smoke.cpp", "tests/export_tests.cpp", "tests/engine_tests.cpp", "tests/timer_tests.cpp", "tests/qt_smoke.cpp",
    "docs/TESTING.md", "docs/GUIDE.md", "SUPPORT.md", "docs/orbit.png", "docs/coffee.svg",
    "docs/default.png", "docs/audio.png", "docs/history.png", "data/locale/en-US.ini",
)}
files.update({
    "RaidLens-Setup.exe": "build/RaidLens-Setup.exe",
    "plugin/raidlens/bin/64bit/raidlens.dll": "build/raidlens.dll",
    "plugin/raidlens/data/locale/en-US.ini": "data/locale/en-US.ini",
})
contents = {dest: (root / src).read_bytes() for dest, src in files.items()}
dll = contents["plugin/raidlens/bin/64bit/raidlens.dll"]
assert dll in contents["RaidLens-Setup.exe"]
pe = struct.unpack_from("<I", dll, 0x3c)[0]
assert dll[pe:pe + 6] == b"PE\0\0\x64\x86", "Expected Windows AMD64"
for symbol in ("obs_module_load", "obs_module_ver", "obs_module_set_pointer", "obs_module_unload"):
    assert symbol.encode() + b"\x00" in dll
assert b"obs_frontend_streaming_start" not in dll
assert b"obs_frontend_streaming_stop" not in dll
assert "https://github.com/Ozanaltin/RaidLens/blob/main/SUPPORT.md".encode("utf-16le") in dll
for name, data in contents.items():
    for token in ("C:\\Users\\", "chatgpt.com/" "library", "lib" "file_", "github_" "pat_", "-----BEGIN " "PRIVATE KEY"):
        for fmt in ("utf-8", "utf-16le"):
            assert token.lower().encode(fmt) not in data.lower(), f"Private data marker in {name}"
assert b"Heroic fixture" not in dll and b"QA_2026" not in dll
for name in [k for k in contents if k.endswith('.cmd')]:
    contents[name]=contents[name].decode("utf-8-sig").replace("\r\n","\n").replace("\n","\r\n").encode("ascii")
contents["SHA256SUMS.txt"] = "".join(
    f"{hashlib.sha256(data).hexdigest()}  {path}\n"
    for path, data in sorted(contents.items())
).encode("ascii")
dest = root / "dist" / (version + ".zip")
dest.parent.mkdir(exist_ok=True)
with zipfile.ZipFile(dest, "w") as out:
    for path, data in sorted(contents.items()):
        info = zipfile.ZipInfo(version + "/" + path, (2026, 12, 23, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        out.writestr(info, data)
with zipfile.ZipFile(dest) as check:
    assert check.testzip() is None
    assert len(check.namelist()) == len(contents)
    for path, data in contents.items():
        assert check.read(version + "/" + path) == data
print(f"Verified {len(contents)} entries in {dest.name} ({dest.stat().st_size} bytes)")

