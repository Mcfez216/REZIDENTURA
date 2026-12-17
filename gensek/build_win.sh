#!/bin/sh
# Cross-compiles dist/Gensek.exe for 64-bit Windows from Linux with the Zig toolchain (pip install ziglang).
# Put the fonts folder beside the exe (the script copies it into dist/).
set -e
cd "$(dirname "$0")"
mkdir -p build/win dist
ZIG="python3 -m ziglang"
R=.
FLAGS="-target x86_64-windows-gnu -O2 -std=c++17 -DNDEBUG -Ithird_party -DUNICODE -D_UNICODE -Wno-misleading-indentation -Isrc -I$R/third_party/imgui -I$R/third_party/imgui/backends"
OBJS=""
for f in src/data.cpp src/mapdata.cpp src/engine.cpp src/republics.cpp src/politics.cpp src/lang.cpp src/events.cpp src/save.cpp src/ui.cpp src/audio.cpp src/main_win32.cpp \
         src/gfx.cpp src/art.cpp src/pixel.cpp \
         $R/third_party/imgui/imgui.cpp $R/third_party/imgui/imgui_draw.cpp $R/third_party/imgui/imgui_tables.cpp $R/third_party/imgui/imgui_widgets.cpp \
         $R/third_party/imgui/backends/imgui_impl_win32.cpp $R/third_party/imgui/backends/imgui_impl_dx11.cpp; do
  o="build/win/$(basename "$f" .cpp).obj"
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ src/game.h -nt "$o" ] || [ src/mapdata.h -nt "$o" ] || [ src/ui.h -nt "$o" ] || [ src/gfx.h -nt "$o" ] || [ src/art.h -nt "$o" ]; then
    echo "  compiling $f"; $ZIG c++ $FLAGS -c "$f" -o "$o"
  fi
  OBJS="$OBJS $o"
done
$ZIG c++ -target x86_64-windows-gnu -O2 $OBJS -o dist/Gensek.exe -municode -Wl,--subsystem,windows -ld3d11 -ld3dcompiler_47 -ldxgi -ldwmapi -lgdi32 -limm32 -luser32 -lkernel32 -lshell32 -lole32 -lwinmm -static -s
mkdir -p dist/fonts && cp -u $R/fonts/*.ttf $R/fonts/OFL-*.txt dist/fonts/
mkdir -p dist/sounds dist/music && cp -u sounds/* dist/sounds/ && cp -u music/* dist/music/
mkdir -p dist/images/photos && cp -u images/*.jpg images/*.png images/CREDITS.txt dist/images/ && cp -u images/photos/*.jpg dist/images/photos/
echo built dist/Gensek.exe
