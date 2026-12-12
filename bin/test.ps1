# Builds, then runs the tests offscreen. Arguments go to ctest, so
# `bin\test.ps1 -V` shows every Qt test function as it runs.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot\build.ps1"
$env:QT_QPA_PLATFORM = 'offscreen'
ctest --test-dir "$root\build-win" --output-on-failure --no-tests=error @args
exit $LASTEXITCODE
