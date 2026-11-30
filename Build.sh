#!/bin/sh
# Builds Launcher, PackageCreator and Tests into the Bin folder.
# Debian/Ubuntu packages: build-essential cmake libcurl4-openssl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
set -e
cd "$(dirname "$0")"
cmake -S . -B Build -DCMAKE_BUILD_TYPE=Release
cmake --build Build --parallel
./Bin/Tests
echo "Build complete. Output: $(pwd)/Bin"
