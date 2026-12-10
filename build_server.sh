#!/bin/sh
# Builds rezserver, the world server, on Linux (Ubuntu: sudo apt install g++).  ./build_server.sh  ->  build/rezserver
set -e
cd "$(dirname "$0")"
mkdir -p build/server
CXX="${CXX:-g++}"
SRC="src/server/rezserver.cpp src/net.cpp src/tls.cpp src/content.cpp src/sim_report.cpp src/sim_centre.cpp src/sim_family.cpp src/sim_rivals.cpp src/sim_ambition.cpp src/sim_service.cpp src/sim_more.cpp src/sim_life2.cpp src/sim_life3.cpp src/sim_station.cpp src/sim_internal.cpp src/sim_engage.cpp src/sim_fun.cpp src/sim_fun2.cpp src/sim_day.cpp src/sim_night.cpp src/sim_career.cpp src/sim_spy.cpp src/sim_tutorial.cpp src/sim_life.cpp src/sim_world.cpp src/sim_events.cpp src/sim_office.cpp src/sim_trade.cpp src/sim_text.cpp src/sim_deputy.cpp src/sim_ops.cpp src/sim_scene.cpp src/sim_realtime.cpp src/sim_world2.cpp src/sim_west.cpp"
$CXX -std=c++17 -O2 -Isrc $SRC -o build/rezserver
echo built build/rezserver
