#!/bin/sh
# Builds the Linux version of the game (dist/linux/Rezidentura) with the Zig toolchain (pip install ziglang),
# against glibc 2.31 so that it runs on any distribution from about 2020 on. Needs the SDL2 development files
# (apt install libsdl2-dev) to build; the player needs only SDL2 itself, which nearly every desktop has (libsdl2-2.0-0).
set -e
cd "$(dirname "$0")"
mkdir -p build/linux dist/linux
ZIG="python3 -m ziglang"
TARGET="-target x86_64-linux-gnu.2.31"
# (Debian and Ubuntu keep one SDL2 header under the architecture's include folder, beside glibc's own: copied out, so
#  that glibc's headers come from Zig and not from this machine)
mkdir -p build/linux/inc/SDL2
for h in /usr/include/x86_64-linux-gnu/SDL2/*.h; do [ -f "$h" ] && cp -u "$h" build/linux/inc/SDL2/; done
[ -d /usr/include/X11 ] && [ ! -e build/linux/inc/X11 ] && ln -s /usr/include/X11 build/linux/inc/X11
SDLINC="-I/usr/include/SDL2 -Ibuild/linux/inc -D_REENTRANT"
FLAGS="$TARGET -O2 -std=c++17 -DNDEBUG -DREZ_SDL_AUDIO -DREZ_OPENSSL_DL -Isrc -Ithird_party -Ithird_party/imgui -Ithird_party/imgui/backends $SDLINC"
OBJS=""
for f in src/content.cpp src/sim_day.cpp src/sim_night.cpp src/sim_career.cpp src/sim_spy.cpp src/sim_tutorial.cpp src/sim_life.cpp src/sim_world.cpp src/sim_events.cpp src/sim_office.cpp src/sim_trade.cpp src/sim_text.cpp src/sim_deputy.cpp src/sim_ops.cpp src/sim_scene.cpp src/sim_realtime.cpp src/sim_world2.cpp src/sim_west.cpp src/sim_report.cpp src/sim_centre.cpp src/sim_family.cpp src/sim_rivals.cpp src/sim_ambition.cpp src/sim_service.cpp src/sim_more.cpp src/sim_life2.cpp src/sim_life3.cpp src/sim_station.cpp src/sim_internal.cpp src/sim_engage.cpp src/sim_fun.cpp src/sim_fun2.cpp \
         src/art.cpp src/pixel.cpp src/gfx.cpp src/skin.cpp src/i18n.cpp src/ui.cpp src/ui_tabs.cpp src/ui_extra.cpp src/ui_launch.cpp src/ui_realtime.cpp src/ui_online.cpp src/ui_coach.cpp src/ui_station.cpp src/ui_internal.cpp src/ui_cases.cpp src/ui_fun.cpp src/casefiles.cpp src/audio.cpp src/net.cpp src/tls.cpp src/main_linux.cpp \
         third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_tables.cpp third_party/imgui/imgui_widgets.cpp \
         third_party/imgui/backends/imgui_impl_sdl2.cpp third_party/imgui/backends/imgui_impl_opengl3.cpp; do
  o="build/linux/$(basename "$f" .cpp).o"
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ src/core.h -nt "$o" ] || [ src/sim.h -nt "$o" ] || [ src/ui.h -nt "$o" ] || [ src/content.h -nt "$o" ] || [ src/gfx.h -nt "$o" ] || [ src/art.h -nt "$o" ] || [ src/skin.h -nt "$o" ] || [ src/records.h -nt "$o" ] || [ src/net.h -nt "$o" ] || [ src/world_config.h -nt "$o" ] || [ src/tls.h -nt "$o" ] || [ src/audio.h -nt "$o" ]; then
    echo "  compiling $f"; $ZIG c++ $FLAGS -c "$f" -o "$o"
  fi
  OBJS="$OBJS $o"
done
SDLSO=/usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0
$ZIG c++ $TARGET -O2 $OBJS $SDLSO -o dist/linux/Rezidentura -ldl -lpthread -lm -Wl,--allow-shlib-undefined -s
echo built dist/linux/Rezidentura
# the download: the program, its folders and the Linux notes, as dist/Rezidentura-<version>-linux-x64.tar.gz
VER=$(sed -n 's/^#define REZ_VERSION "\(.*\)"/\1/p' src/ui.h)
if [ manual.txt -nt "Officer's Handbook.pdf" ] || [ tools/make_handbook.py -nt "Officer's Handbook.pdf" ]; then
  python3 tools/make_handbook.py || echo "the PDF handbook was not rebuilt"
fi
P=build/linux/package/Rezidentura
rm -rf build/linux/package && mkdir -p "$P"
cp dist/linux/Rezidentura "$P/"
cp -r fonts music sounds photos "$P/"
cp manual.txt README.txt "Officer's Handbook.pdf" "$P/"
cp linux/README-LINUX.txt linux/portable.txt linux/add-to-menu.sh linux/rezidentura.png linux/rezidentura.bmp "$P/"
chmod 755 "$P/Rezidentura" "$P/add-to-menu.sh"
tar -czf "dist/Rezidentura-$VER-linux-x64.tar.gz" -C build/linux/package Rezidentura
echo "built dist/Rezidentura-$VER-linux-x64.tar.gz"
