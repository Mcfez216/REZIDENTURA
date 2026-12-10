#!/bin/sh
# Makes the two server-only downloads, without the game:
#   dist/Rezidentura-Server-<version>-linux-x64.tar.gz   rezserver (static: runs on any x86-64 Linux), install.sh, uninstall.sh, the service file
#   dist/Rezidentura-Server-<version>-windows.zip        rezserver.exe, start-server.bat
# Needs zig (pip install ziglang) for the static Linux build; run build_win.sh first for rezserver.exe.
set -e
cd "$(dirname "$0")/.."
VER=$(sed -n 's/^#define REZ_VERSION "\(.*\)"/\1/p' src/ui.h)
SRC=$(sed -n 's/^SRC="\(.*\)"$/\1/p' build_server.sh)
mkdir -p build dist
echo "building rezserver $VER for Linux (static, musl)"
python3 -m ziglang c++ -target x86_64-linux-musl -std=c++17 -O2 -Isrc $SRC -static -s -o build/rezserver-linux
[ -f dist/rezserver.exe ] || { echo "dist/rezserver.exe is missing: run build_win.sh first"; exit 1; }
T=build/server-package
rm -rf "$T" && mkdir -p "$T/rezidentura-server" "$T/win"
L="$T/rezidentura-server"
cp build/rezserver-linux "$L/rezserver"
cp server/package/install.sh server/package/uninstall.sh server/package/rezserver.service server/package/README-SERVER.txt "$L/"
echo "$VER" > "$L/VERSION"
chmod 755 "$L/rezserver" "$L/install.sh" "$L/uninstall.sh"
tar -czf "dist/Rezidentura-Server-$VER-linux-x64.tar.gz" -C "$T" rezidentura-server
cp dist/rezserver.exe server/start-server.bat "$T/win/"
sed 's/$/\r/' server/package/README-SERVER.txt > "$T/win/README-SERVER.txt"
echo "$VER" > "$T/win/VERSION"
rm -f "dist/Rezidentura-Server-$VER-windows.zip"
(cd "$T/win" && zip -q "../../../dist/Rezidentura-Server-$VER-windows.zip" rezserver.exe start-server.bat README-SERVER.txt VERSION)
echo "built dist/Rezidentura-Server-$VER-linux-x64.tar.gz"
echo "built dist/Rezidentura-Server-$VER-windows.zip"
