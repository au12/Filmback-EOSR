#!/bin/sh
# What this camera brings to the Film Lab of all cameras, https://github.com/au12/Filmback:
# its engine for the browser, its screen and its buttons, photos to take with it, and a few
# words about it. Needs clang and wasm-ld, and `make card host` before.
#
#     web/lab.sh build/lab
#
# The same commit gives the same engine.wasm, byte for byte, on any computer with the same
# clang. The Film Lab checks that.
#
# GPL-2.0-or-later. Part of Filmback.
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build/lab}
CLANG=${CLANG:-clang}
rm -rf "$OUT"; mkdir -p "$OUT/raw" "$OUT/view"
$CLANG --target=wasm32 -O3 -mbulk-memory -ffreestanding -fno-builtin -fno-strict-aliasing -ffp-contract=off -fvisibility=hidden -nostdlib -Wall -Wextra \
    -Wno-unknown-attributes -DFB_WEB "-DVERSION=\"$(cat VERSION)\"" -Iweb/inc -Iengine \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,-z,stack-size=262144 -Wl,--strip-all \
    -o "$OUT/engine.wasm" web/lab.c web/cam.c web/mem.c engine/*.c app/*.c app/pages/*.c
cp web/camera.json web/screen.js web/screen.css web/body.js "$OUT/"
sed -i "s/^{\$/{\n  \"version\": \"$(cat VERSION)\",/" "$OUT/camera.json"
cp build/card/FILMBACK/SAMPLE.NEG "$OUT/raw/"
python3 web/photos.py docs/photos "$OUT"
echo "For the Film Lab: $OUT"
