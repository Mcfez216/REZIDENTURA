#!/bin/sh
# Builds GENSEK for Linux (build/linux/gensek) with the system g++ and SDL2 (apt install libsdl2-dev).
set -e
cd "$(dirname "$0")"
mkdir -p build/linux
R=.
FLAGS="-O2 -std=c++17 -DNDEBUG -DREZ_SDL_AUDIO -Ithird_party -Wno-misleading-indentation -Isrc -I$R/third_party/imgui -I$R/third_party/imgui/backends $(sdl2-config --cflags)"
OBJS=""
for f in src/data.cpp src/mapdata.cpp src/engine.cpp src/republics.cpp src/politics.cpp src/lang.cpp src/events.cpp src/save.cpp src/ui.cpp src/audio.cpp src/main_sdl.cpp \
         src/gfx.cpp src/art.cpp src/pixel.cpp \
         $R/third_party/imgui/imgui.cpp $R/third_party/imgui/imgui_draw.cpp $R/third_party/imgui/imgui_tables.cpp $R/third_party/imgui/imgui_widgets.cpp \
         $R/third_party/imgui/backends/imgui_impl_sdl2.cpp $R/third_party/imgui/backends/imgui_impl_opengl3.cpp; do
  o="build/linux/$(basename "$f" .cpp).o"
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ src/game.h -nt "$o" ] || [ src/mapdata.h -nt "$o" ] || [ src/ui.h -nt "$o" ] || [ src/gfx.h -nt "$o" ] || [ src/art.h -nt "$o" ]; then
    echo "  compiling $f"; g++ $FLAGS -c "$f" -o "$o"
  fi
  OBJS="$OBJS $o"
done
g++ $OBJS -o build/linux/gensek $(sdl2-config --libs) -ldl -lpthread
echo built build/linux/gensek
