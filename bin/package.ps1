# Builds the app as one standalone .exe in dist\, against MSYS2's static Qt
# (pacman -S mingw-w64-ucrt-x86_64-qt6-static): Qt, its QML and plugins, and
# the C++ runtime are all inside, so it runs on any 64-bit Windows 10 or later
# with nothing else to install. Share that one file. The terminal version,
# dist\relaylift-tui.exe, is built beside it the same way, with no Qt at all.
# With -Install it also copies both to %LOCALAPPDATA%\Programs and adds a
# Start menu shortcut for each, so they're launched like any other app.
param([switch]$Install)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\env.ps1"

$root = Split-Path $PSScriptRoot -Parent
$cmakeLists = Get-Content "$root\CMakeLists.txt" -Raw
$app = [regex]::Match($cmakeLists, 'project\((\w+)').Groups[1].Value
$name = [regex]::Match($cmakeLists, 'set\(APP_DISPLAY_NAME "([^"]+)"\)').Groups[1].Value
$tuiName = [regex]::Match($cmakeLists, 'set\(TUI_DISPLAY_NAME "([^"]+)"\)').Groups[1].Value
$tui = 'relaylift-tui'

$staticQt = if ($script:msysBin) { Join-Path (Split-Path $script:msysBin -Parent) 'qt6-static' }
if (-not $staticQt -or -not (Test-Path "$staticQt\lib\cmake\Qt6\Qt6Config.cmake")) {
    throw "Static Qt not found: in an MSYS2 shell, run pacman -S mingw-w64-ucrt-x86_64-qt6-static"
}

$build = "$root\build-static"
# The libraries Qt itself uses (FreeType, HarfBuzz, libpng, zlib...) are found
# as static archives too, not as the DLLs MSYS2 also has.
$log = cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$staticQt" `
    "-DCMAKE_FIND_LIBRARY_SUFFIXES=.a" -DBUILD_TESTING=OFF 2>&1
if ($LASTEXITCODE) { $log | Write-Host; throw "cmake configure failed" }
cmake --build $build --target $app $tui --parallel
if ($LASTEXITCODE) { throw "build failed" }

New-Item -ItemType Directory -Force "$root\dist" | Out-Null
$strip = Get-Command strip -ErrorAction SilentlyContinue
$objdump = Get-Command objdump -ErrorAction SilentlyContinue
function Copy-Exe($from, $to) {
    Copy-Item $from $to -Force
    if ($strip) { & $strip.Source --strip-all $to }
    # Every DLL it still names should be one Windows itself provides.
    if ($objdump) {
        $dlls = & $objdump.Source -p $to | Select-String 'DLL Name: (\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }
        $foreign = $dlls | Where-Object { -not (Test-Path (Join-Path $env:SystemRoot "System32\$_")) -and $_ -notmatch '^api-ms-win-' }
        if ($foreign) { Write-Warning "$(Split-Path $to -Leaf) still needs DLLs Windows doesn't have: $($foreign -join ', ')" }
    }
    Write-Output ("{0}  ({1:N1} MB)" -f $to, ((Get-Item $to).Length / 1MB))
}
$exe = "$root\dist\$name.exe"
$tuiExe = "$root\dist\$tui.exe"
Copy-Exe "$build\$app.exe" $exe
Copy-Exe "$build\$tui.exe" $tuiExe

if ($Install) {
    $target = Join-Path $env:LOCALAPPDATA "Programs\$name"
    # An earlier version installed a folder of Qt DLLs, plugins and QML
    # modules here (it has a qt.conf); the single exe replaces all of it.
    if (Test-Path (Join-Path $target 'qt.conf')) {
        Get-ChildItem $target -Force | Remove-Item -Recurse -Force
    }
    New-Item -ItemType Directory -Force $target | Out-Null
    Copy-Item $exe "$target\$name.exe" -Force
    Copy-Item $tuiExe "$target\$tui.exe" -Force
    $shell = New-Object -ComObject WScript.Shell
    $programs = [Environment]::GetFolderPath('Programs')
    foreach ($shortcut in @(@($name, "$name.exe"), @($tuiName, "$tui.exe"))) {
        $link = $shell.CreateShortcut((Join-Path $programs "$($shortcut[0]).lnk"))
        $link.TargetPath = Join-Path $target $shortcut[1]
        $link.WorkingDirectory = $target
        $link.Save()
    }
    Write-Output "Installed to $target, with Start menu shortcuts for $name and $tuiName."
}
