#!/bin/sh
# Linux: builds the two test programs. Neither needs a display.
#   build/bot      plays whole careers with no screen and prints how they went
#   build/uitest   runs the real screens through a software rasteriser, clicks through them by script,
#                  and writes PNG screenshots
#   ./build_test.sh bot    builds only the first
set -e
cd "$(dirname "$0")"
mkdir -p build
CXX="${CXX:-g++}"
FLAGS="-std=c++17 -O2 -g -Wall -Wextra -Wno-unused-parameter -Isrc -Ithird_party/imgui"
HDRS="src/core.h src/sim.h src/content.h src/ui.h src/bot.h src/gfx.h src/art.h src/records.h src/skin.h src/net.h src/world_config.h src/tls.h"
obj() {  # obj <source> <object>
  stale=0
  [ -f "$2" ] || stale=1
  for h in "$1" $HDRS; do [ -f "$h" ] && [ "$h" -nt "$2" ] && stale=1; done
  if [ $stale = 1 ]; then echo "  compiling $1"; $CXX $FLAGS -c "$1" -o "$2"; fi
}
SIMSRC="content sim_report sim_centre sim_family sim_rivals sim_ambition sim_service sim_more sim_life2 sim_life3 sim_station sim_internal sim_engage sim_fun sim_fun2 sim_day sim_night sim_career sim_spy sim_tutorial sim_life sim_world sim_events sim_office sim_trade sim_text sim_deputy sim_ops sim_scene sim_realtime sim_world2 sim_west"
for f in $SIMSRC bot; do obj src/$f.cpp build/$f.o; done
SIM=""; for f in $SIMSRC; do SIM="$SIM build/$f.o"; done
$CXX -o build/bot $SIM build/bot.o
echo built build/bot
[ "$1" = "bot" ] && exit 0
for f in art pixel gfx skin i18n ui ui_tabs ui_extra ui_launch ui_realtime ui_online ui_coach ui_station ui_internal ui_cases ui_fun casefiles audio net main_test; do obj src/$f.cpp build/$f.o; done
# the test build's secure connections use OpenSSL (the Windows game uses Schannel)
{ [ -f build/tls.o ] && [ ! src/tls.cpp -nt build/tls.o ] && [ ! src/tls.h -nt build/tls.o ]; } || { echo "  compiling src/tls.cpp"; $CXX $FLAGS -DREZ_OPENSSL -c src/tls.cpp -o build/tls.o; }
for f in imgui imgui_draw imgui_tables imgui_widgets; do
  { [ -f build/$f.o ] && [ ! third_party/imgui/$f.cpp -nt build/$f.o ] && [ ! third_party/imgui/imgui.h -nt build/$f.o ]; } || { echo "  compiling $f.cpp"; $CXX -std=c++17 -O2 -Ithird_party/imgui -c third_party/imgui/$f.cpp -o build/$f.o; }
done
$CXX -o build/uitest $SIM build/art.o build/pixel.o build/gfx.o build/skin.o build/i18n.o build/ui.o build/ui_tabs.o build/ui_extra.o build/ui_launch.o build/ui_realtime.o build/ui_online.o build/ui_coach.o build/ui_station.o build/ui_internal.o build/ui_cases.o build/ui_fun.o build/casefiles.o build/audio.o build/net.o build/tls.o build/main_test.o build/imgui.o build/imgui_draw.o build/imgui_tables.o build/imgui_widgets.o -lssl -lcrypto
$CXX -std=c++17 -O2 -Isrc -o build/servertest src/server/servertest.cpp build/net.o build/tls.o $SIM -lssl -lcrypto
echo built build/uitest build/servertest
