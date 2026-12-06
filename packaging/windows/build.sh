#!/bin/bash
# Runs inside the relaylift-windows image (see bin/windows): cross-compiles
# Relay Lift with MinGW, gathers what it needs from Qt beside it, and zips the
# folder into /out. The sources are mounted read-only at /src.
set -euo pipefail

version=$(sed -n 's/.*setApplicationVersion("\([^"]*\)").*/\1/p' /src/src/main.cpp)
build=/tmp/build
mkdir -p "$build"

# The icon, rendered from the SVG at the sizes Windows asks for.
for size in 16 24 32 48 64 128 256; do
    rsvg-convert -w $size -h $size /src/share/relaylift.svg -o "$build/icon-$size.png"
done
magick "$build"/icon-{16,24,32,48,64,128,256}.png "$build/relaylift.ico"

if ! mingw64-cmake -S /src -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DRELAYLIFT_ICON="$build/relaylift.ico" \
        >"$build/configure.log" 2>&1; then
    cat "$build/configure.log" >&2
    exit 1
fi
if ! cmake --build "$build" --target relaylift >"$build/build.log" 2>&1; then
    cat "$build/build.log" >&2
    exit 1
fi

python3 /src/packaging/windows/deploy.py "$build/relaylift.exe" "/tmp/Relay Lift" "$version"
cd /tmp
rm -f "/out/relaylift-$version-windows-x64.zip"
zip -qr9 "/out/relaylift-$version-windows-x64.zip" "Relay Lift"
echo "/out/relaylift-$version-windows-x64.zip"
