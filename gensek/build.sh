#!/bin/sh
# Builds and runs the headless test (build/test). Usage: ./build.sh [games]
set -e
cd "$(dirname "$0")"
mkdir -p build
g++ -std=c++17 -O2 -g -Wall -Wno-unused-parameter -Wno-unused-variable -Wno-misleading-indentation \
    src/data.cpp src/mapdata.cpp src/engine.cpp src/republics.cpp src/politics.cpp src/lang.cpp src/events.cpp src/save.cpp src/test.cpp -o build/test
./build/test "${1:-40}"
