# Dot-sourced by the other scripts in bin\: puts MSYS2's UCRT64 toolchain and
# Qt on PATH for this session, unless cmake and Qt are already reachable.
$script:msysBin = $null
foreach ($candidate in @($env:MSYS2_ROOT, 'D:\msys64', 'C:\msys64')) {
    if ($candidate -and (Test-Path "$candidate\ucrt64\bin\qmake6.exe")) {
        $script:msysBin = "$candidate\ucrt64\bin"
        break
    }
}
if ($script:msysBin) {
    if (-not ($env:PATH -split ';' -contains $script:msysBin)) {
        $env:PATH = "$script:msysBin;$env:PATH"
    }
} elseif (-not (Get-Command cmake -ErrorAction SilentlyContinue) -or -not $env:CMAKE_PREFIX_PATH) {
    throw "Qt 6 not found: install MSYS2 with mingw-w64-ucrt-x86_64-qt6-declarative, -qt6-svg, -cmake, -ninja and -gcc (set MSYS2_ROOT if it isn't in C:\msys64 or D:\msys64), or set CMAKE_PREFIX_PATH to another Qt 6."
}
