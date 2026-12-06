#!/usr/bin/env python3
"""Gathers what relaylift.exe needs from the MinGW Qt into one folder that runs
on any 64-bit Windows: the Qt and MinGW DLLs it links (found by walking the
import tables), the plugins Qt loads at run time, and the QML modules the
window imports. Run by build.sh inside the relaylift-windows image.

    deploy.py <relaylift.exe> <folder> <version>
"""

import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path("/usr/x86_64-w64-mingw32/sys-root/mingw")
BIN = ROOT / "bin"
QT = ROOT / "lib/qt6"
OBJDUMP = "x86_64-w64-mingw32-objdump"

# Plugins Qt loads by name rather than by link: the window system (and the
# offscreen one, for drawing the window without a display), SVG for the
# icon, and the media backend behind the audio output.
PLUGINS = [
    "platforms/qwindows.dll",
    "platforms/qoffscreen.dll",
    "imageformats/qsvg.dll",
    "iconengines/qsvgicon.dll",
    "multimedia/windowsmediaplugin.dll",
]

# The QML modules Main.qml and its components import, and the ones those
# pull in. Of the Controls styles only Material (and Basic, which it builds
# on) is used.
QML = [
    "QtQml",
    "QtQuick/Controls/impl",
    "QtQuick/Controls/Basic",
    "QtQuick/Controls/Material",
    "QtQuick/Templates",
    "QtQuick/Layouts",
    "QtQuick/Window",
    "QtQuick/Effects",
    "QtQuick/Shapes",
]
# The files directly in QtQuick/ and QtQuick/Controls/ (the qmldir and the
# plugin), without the subfolders not listed above.
QML_FLAT = ["QtQuick", "QtQuick/Controls"]
SKIP = re.compile(r"\.(debug|a|prl|qmltypes|pdb)$|\.cmake$|/designer/")


def imports(dll: Path) -> list[str]:
    out = subprocess.run([OBJDUMP, "-p", str(dll)], capture_output=True, text=True, check=True).stdout
    return re.findall(r"DLL Name: (\S+)", out)


def main() -> None:
    exe, folder, version = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    shutil.copy2(exe, folder / exe.name)

    for plugin in PLUGINS:
        target = folder / "plugins" / plugin
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(QT / "plugins" / plugin, target)

    def copy_tree(rel: str, flat: bool) -> None:
        source = QT / "qml" / rel
        for path in source.rglob("*") if not flat else source.iterdir():
            if path.is_dir() or SKIP.search(str(path)):
                continue
            target = folder / "qml" / path.relative_to(QT / "qml")
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, target)

    for module in QML:
        copy_tree(module, flat=False)
    for module in QML_FLAT:
        copy_tree(module, flat=True)

    # Every DLL anything here imports, if MinGW's Qt provides it; the rest
    # are Windows' own.
    pending = [p for p in folder.rglob("*") if p.suffix in (".exe", ".dll")]
    have: set[str] = set()
    while pending:
        for name in imports(pending.pop()):
            key = name.lower()
            if key in have:
                continue
            have.add(key)
            source = next((p for p in BIN.iterdir() if p.name.lower() == key), None)
            if source is not None:
                shutil.copy2(source, folder / source.name)
                pending.append(folder / source.name)

    # Shipped without their symbols: half the size, and nobody here debugs
    # the DLLs.
    binaries = [str(p) for p in folder.rglob("*") if p.suffix in (".exe", ".dll")]
    subprocess.run(["x86_64-w64-mingw32-strip", "--strip-unneeded", *binaries], check=True)

    (folder / "qt.conf").write_text("[Paths]\nPlugins = plugins\nQmlImports = qml\n")
    shutil.copy2("/src/LICENSE", folder / "LICENSE.txt")
    (folder / "README.txt").write_text(
        f"Relay Lift {version}\r\n"
        "\r\n"
        "A simulation of vintage relay-logic passenger elevators.\r\n"
        "Double-click relaylift.exe to run it. Nothing needs installing; keep\r\n"
        "the files in this folder together. Press ? in the window for the keys.\r\n"
        "\r\n"
        "Relay Lift is licensed under the terms in LICENSE.txt. It is built with\r\n"
        "Qt (https://www.qt.io), used under the GNU LGPL version 3, and the\r\n"
        "MinGW-w64 runtime; their DLLs here are unmodified, and can be replaced\r\n"
        "with other builds of the same versions.\r\n"
    )
    size = sum(p.stat().st_size for p in folder.rglob("*") if p.is_file())
    print(f"{folder}: {sum(1 for _ in folder.rglob('*'))} files, {size / 1e6:.0f} MB")


if __name__ == "__main__":
    main()
