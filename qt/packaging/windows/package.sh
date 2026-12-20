#!/bin/bash
# Packages Vela Player for Windows (run from Git Bash after "build.bat", in a shell with the Visual Studio
# environment, e.g. the GitHub Actions job):
#   qt/packaging/windows/package.sh <ffmpeg.exe> [out dir]
# → <out>/Vela-Player-Setup-<version>-x64.exe (installer, needs NSIS), Vela-Player-Portable-<version>-x64.zip and
#   Vela-Player-<version>-x64.msix (for the Microsoft Store, needs makeappx from the Windows SDK).
# The app folder: the program, Qt's files (windeployqt), libVLC (app/vendor/vlc, from app/scripts/fetch-vlc.js),
# the slim FFmpeg, the FluidR3 Mono SoundFont, keys.json (OpenSubtitles, from a secret) and the C++ runtime.
set -euo pipefail
cd "$(dirname "$0")/../.."                       # qt/
FFMPEG=${1:?ffmpeg.exe}
OUT=$(realpath -m "${2:-dist}")
VERSION=$(sed -n 's/^project(velaplayer VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
QT_DIR=${QT_DIR:-$([ -n "${QT_ROOT_DIR:-}" ] && cygpath -u "$QT_ROOT_DIR" || echo /c/Qt/6.8.3/msvc2022_64)}
APP=deploy/Vela\ Player
rm -rf deploy; mkdir -p "$APP" "$OUT"
cp "build/Vela Player.exe" "$APP/"
"$QT_DIR/bin/windeployqt.exe" --release --qmldir qml --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime "$APP/Vela Player.exe"
# only the Basic style of Qt Quick Controls is used (everything is drawn by the app): the other styles go
for st in Material Imagine Fusion Universal FluentWinUI3 Windows; do
  rm -rf "$APP/qml/QtQuick/Controls/$st"
  rm -f "$APP"/Qt6QuickControls2${st}*.dll
done
# Direct3D 12 shader compiler: Qt draws with Direct3D 11 here
rm -rf "$APP/qml/QtQuick/NativeStyle" "$APP/vc_redist.x64.exe" "$APP/dxcompiler.dll" "$APP/dxil.dll"
# the C++ runtime next to the program (app-local), so nothing needs installing first
REDIST=$(ls -d "${VCToolsRedistDir:-/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Redist/MSVC/latest/}"x64/Microsoft.VC*.CRT 2>/dev/null | head -1 || true)
if [ -z "$REDIST" ]; then REDIST=$(ls -d "/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Redist/MSVC/"*/x64/Microsoft.VC*.CRT 2>/dev/null | tail -1 || true); fi
cp "$REDIST"/{msvcp140.dll,msvcp140_1.dll,msvcp140_2.dll,vcruntime140.dll,vcruntime140_1.dll,concrt140.dll} "$APP/"
# (-p: the files keep their times, which libVLC's plugin cache, plugins.dat, checks; with new times it was ignored and every
# start loaded all ~300 plugins, #142)
cp -rp ../app/vendor/vlc "$APP/vlc"
# (a check in the log: how many plugins match plugins.dat, by name, size and time)
python - "$APP/vlc/plugins" <<'PY' || true
import os, struct, sys
P = sys.argv[1]; d = open(os.path.join(P, "plugins.dat"), "rb").read(); ok = bad = 0
for root, _, files in os.walk(P):
    for f in (x for x in files if x.endswith(".dll")):
        full = os.path.join(root, f); st = os.stat(full); rel = os.path.relpath(full, P); i = d.find(rel.encode())
        w = d[i:i + len(rel) + 64] if i >= 0 else b""
        ok, bad = (ok + 1, bad) if i >= 0 and struct.pack("<q", int(st.st_mtime)) in w and struct.pack("<Q", st.st_size) in w else (ok, bad + 1)
print(f"libVLC plugin cache: {ok} plugins match, {bad} don't")
PY
cp "$FFMPEG" "$APP/ffmpeg.exe"
mkdir -p "$APP/assets" && cp ../app/assets/FluidR3Mono_GM.sf3 "$APP/assets/"
[ -f keys.json ] && cp keys.json "$APP/" || true
cp ../LICENSE "$APP/LICENSE.txt" 2>/dev/null || true
du -sh "$APP"

# installer
MAKENSIS=$(command -v makensis || echo "/c/Program Files (x86)/NSIS/makensis.exe")
if [ -x "$MAKENSIS" ] || command -v makensis >/dev/null; then
  SRC=$(cygpath -w "$(realpath "$APP")")
  ( cd packaging/windows && "$MAKENSIS" -V2 "-DVERSION=$VERSION" "-DSRC=$SRC" "-DOUT=$(cygpath -w "$OUT")\\Vela-Player-Setup-$VERSION-x64.exe" installer.nsi )
else
  echo "NSIS not found: no installer"
  [ -z "${CI:-}" ] || exit 1   # on the build server the installer is required
fi

# portable: the same folder with a "portable" file (the app keeps its data in "data" next to it)
touch "$APP/portable"
( cd deploy && rm -f "$OUT/Vela-Player-Portable-$VERSION-x64.zip" && (command -v 7z >/dev/null && 7z a -tzip -mx=7 "$(cygpath -w "$OUT")\\Vela-Player-Portable-$VERSION-x64.zip" "Vela Player" >/dev/null \
  || powershell -NoProfile -Command "Compress-Archive -Path 'Vela Player' -DestinationPath '$(cygpath -w "$OUT")\\Vela-Player-Portable-$VERSION-x64.zip'") )
rm "$APP/portable"

# Microsoft Store: the same folder as an MSIX package (packaging/windows/msix: the manifest with the Store's identity, the
# tiles). Not signed: the Store signs it. Not for the release page (it only installs from the Store).
MAKEAPPX=$(command -v makeappx || ls "/c/Program Files (x86)/Windows Kits/10/bin/"10.*/x64/makeappx.exe 2>/dev/null | tail -1 || true)
if [ -n "$MAKEAPPX" ]; then
  MSIX=deploy/msix; rm -rf "$MSIX"; cp -rp "$APP" "$MSIX"
  sed "s/@VERSION@/$VERSION/" packaging/windows/msix/AppxManifest.xml > "$MSIX/AppxManifest.xml"
  cp -r packaging/windows/msix/Tiles "$MSIX/"
  "$MAKEAPPX" pack -o -d "$(cygpath -w "$MSIX")" -p "$(cygpath -w "$OUT")\\Vela-Player-$VERSION-x64.msix" | tail -3
  rm -rf "$MSIX"
else
  echo "makeappx not found: no MSIX"
  [ -z "${CI:-}" ] || exit 1
fi
ls -la "$OUT"
