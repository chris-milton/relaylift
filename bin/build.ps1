# Builds the app and its tests into build-win\ on Windows, with Qt 6 from MSYS2's
# UCRT64 environment (pacman -S mingw-w64-ucrt-x86_64-qt6-declarative ...).
# Finds MSYS2 at $env:MSYS2_ROOT, D:\msys64 or C:\msys64; with another Qt (the
# Qt installer's MSVC or MinGW kit), set CMAKE_PREFIX_PATH and have cmake on PATH.
param([string]$Config = 'Release')
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\env.ps1"

$root = Split-Path $PSScriptRoot -Parent
$log = cmake -S $root -B "$root\build-win" -G Ninja "-DCMAKE_BUILD_TYPE=$Config" 2>&1
if ($LASTEXITCODE) { $log | Write-Host; throw "cmake configure failed" }
cmake --build "$root\build-win" --parallel
if ($LASTEXITCODE) { throw "build failed" }
