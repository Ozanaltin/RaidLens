# SPDX-License-Identifier: GPL-2.0-or-later
# Build and test locally. This script never installs the plugin or opens OBS.
[CmdletBinding()]
param(
    [string]$Compiler,
    [string]$ObsBin,
    [switch]$Package
)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    if (-not $Compiler) {
        $Compiler = Join-Path $env:ProgramFiles 'Windhawk\Compiler\bin\clang++.exe'
        if (-not (Test-Path -LiteralPath $Compiler)) {
            $Compiler = (Get-Command x86_64-w64-mingw32-clang++.exe -CommandType Application).Source
        }
    }
    $flags = @('--target=x86_64-w64-mingw32','-std=c++20','-static','-O2','-Wall','-Wextra',
        '-Wno-missing-field-initializers','-municode','-D_WIN32_WINNT=0x0A00','-Wl,--no-insert-timestamp')
    $libs = @('-lgdiplus','-lgdi32','-lole32','-lshell32','-luuid','-lcomctl32','-luser32')
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & $Compiler @flags -shared src\plugin.cpp -o build\raidlens.dll @libs -s
    if ($LASTEXITCODE) { throw 'RaidLens compilation failed.' }
    Write-Host 'Built the Windows x64 plugin.'
    & $Compiler @flags src\setup.cpp -o build\RaidLens-Setup.exe -s
    if ($LASTEXITCODE) { throw 'Setup build failed.' }
    $tests = @('engine_tests','timer_tests','key_exit_tests','orbit_tests','dock_smoke')
    if ($ObsBin) {
        $ObsBin = (Resolve-Path -LiteralPath $ObsBin).Path
        $tests += @('hotkey_tests','qt_smoke','converter_tests','export_tests','history_tests','core_tests','resolve')
    }
    foreach ($test in $tests) {
        $exe = ".\build\$test.exe"
        & $Compiler @flags "tests\$test.cpp" -o $exe @libs
        if ($LASTEXITCODE) { throw "Failed building $test." }
        if ($test -in @('hotkey_tests','qt_smoke','converter_tests','export_tests','history_tests','core_tests','resolve')) { & $exe $ObsBin } else { & $exe }
        if ($LASTEXITCODE) { throw "$test returned $LASTEXITCODE." }
    }
    if ($Package) {
        & python .\package.py
        if ($LASTEXITCODE) { throw 'Package creation failed.' }
    }
    Get-FileHash -Algorithm SHA256 -LiteralPath .\build\raidlens.dll
} finally {
    Pop-Location
}
