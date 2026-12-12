# Builds the app as one standalone .exe in dist\, against MSYS2's static Qt
# (pacman -S mingw-w64-ucrt-x86_64-qt6-static): Qt, its QML and plugins, and
# the C++ runtime are all inside, so it runs on any 64-bit Windows 10 or later
# with nothing else to install. Share that one file.
# With -Install it also copies the exe to %LOCALAPPDATA%\Programs and adds a
# Start menu shortcut, so the app is launched like any other.
param([switch]$Install)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\env.ps1"

$root = Split-Path $PSScriptRoot -Parent
$cmakeLists = Get-Content "$root\CMakeLists.txt" -Raw
$app = [regex]::Match($cmakeLists, 'project\((\w+)').Groups[1].Value
$name = [regex]::Match($cmakeLists, 'set\(APP_DISPLAY_NAME "([^"]+)"\)').Groups[1].Value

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
cmake --build $build --target $app --parallel
if ($LASTEXITCODE) { throw "build failed" }

New-Item -ItemType Directory -Force "$root\dist" | Out-Null
$exe = "$root\dist\$name.exe"
Copy-Item "$build\$app.exe" $exe -Force
$strip = Get-Command strip -ErrorAction SilentlyContinue
if ($strip) { & $strip.Source --strip-all $exe }

# Every DLL it still names should be one Windows itself provides.
$objdump = Get-Command objdump -ErrorAction SilentlyContinue
if ($objdump) {
    $dlls = & $objdump.Source -p $exe | Select-String 'DLL Name: (\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }
    $foreign = $dlls | Where-Object { -not (Test-Path (Join-Path $env:SystemRoot "System32\$_")) -and $_ -notmatch '^api-ms-win-' }
    if ($foreign) { Write-Warning "Still needs DLLs Windows doesn't have: $($foreign -join ', ')" }
}

Write-Output ("{0}  ({1:N1} MB)" -f $exe, ((Get-Item $exe).Length / 1MB))

if ($Install) {
    $target = Join-Path $env:LOCALAPPDATA "Programs\$name"
    # An earlier version installed a folder of Qt DLLs, plugins and QML
    # modules here (it has a qt.conf); the single exe replaces all of it.
    if (Test-Path (Join-Path $target 'qt.conf')) {
        Get-ChildItem $target -Force | Remove-Item -Recurse -Force
    }
    New-Item -ItemType Directory -Force $target | Out-Null
    Copy-Item $exe "$target\$name.exe" -Force
    $shell = New-Object -ComObject WScript.Shell
    $link = $shell.CreateShortcut((Join-Path ([Environment]::GetFolderPath('Programs')) "$name.lnk"))
    $link.TargetPath = "$target\$name.exe"
    $link.WorkingDirectory = $target
    $link.Save()
    Write-Output "Installed to $target, with a Start menu shortcut."
}
