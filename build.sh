#!/bin/sh
# Tests the mod and builds dist/SkipCheckpoint.zip.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
SAN="-std=c++20 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
g++ $SAN -Wall -Wextra tests/logic_test.cpp -o "$T/logic"
"$T/logic"
g++ $SAN -DSKIPCP_TEST -Itests/shim -Ithird_party/vise tests/host_test.cpp -o "$T/host"
ASAN_OPTIONS=detect_leaks=0 "$T/host"
rm -rf dist
mkdir -p dist
python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++20 -Os -s -Wall -Wextra -shared -Ithird_party/vise src/plugin.cpp -o "$T/SkipCheckpoint.asi"
cp "$T/SkipCheckpoint.asi" SkipCheckpoint.ini dist/
cp LICENSE dist/LICENSE.txt
cp THIRD_PARTY.txt dist/
(cd dist && python3 -m zipfile -c SkipCheckpoint.zip SkipCheckpoint.asi SkipCheckpoint.ini LICENSE.txt THIRD_PARTY.txt)
sha256sum dist/SkipCheckpoint.asi dist/SkipCheckpoint.zip
