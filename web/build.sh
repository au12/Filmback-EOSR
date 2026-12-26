#!/bin/sh
# Puts the Film Lab together: the engine and the camera for the browser, the page, the films,
# and photos to try them on. Needs clang and wasm-ld, and for the raws `make card` before.
#
#     web/build.sh build/site
#
# GPL-2.0-or-later. Part of Filmback.
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build/site}
CLANG=${CLANG:-clang}
rm -rf "$OUT"; mkdir -p "$OUT/films" "$OUT/photos/small" "$OUT/photos/raw"
$CLANG --target=wasm32 -O3 -mbulk-memory -ffreestanding -fno-builtin -fno-strict-aliasing -ffp-contract=off -fvisibility=hidden -nostdlib -Wall -Wextra \
    -Wno-unknown-attributes -DFB_WEB "-DVERSION=\"$(cat VERSION)\"" -Iweb/inc -Iengine \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,-z,stack-size=262144 -Wl,--strip-all \
    -o "$OUT/filmback.wasm" web/lab.c web/cam.c web/mem.c engine/*.c app/*.c app/pages/*.c
cp web/page/* "$OUT/"
cp films/*.FLM films/ORDER.TXT films/LICENSE.md "$OUT/films/"
cp docs/photos/*.jpg "$OUT/photos/"
cp icon.png icon.svg docs/OFL.txt "$OUT/"
cp build/card/FILMBACK/SAMPLE.NEG "$OUT/photos/raw/"
python3 web/photos.py "$OUT/photos"
sed -i "s/@VERSION@/$(cat VERSION)/g" "$OUT/index.html"
# so that a browser takes the new files at once, and not the ones it has kept
STAMP=$(cat web/page/*.js web/page/*.css "$OUT/filmback.wasm" | cksum | cut -d' ' -f1)
sed -i "s/\(style\.css\|lab\.js\)\"/\1?$STAMP\"/g" "$OUT/index.html"
sed -i "s/\(recipe\.js\|can\.js\|controls\.js\|engine\.js\|worker\.js\|roll\.js\|camera\.js\|crc\.js\|body\.js\|filmback\.wasm\)\"/\1?$STAMP\"/g" "$OUT"/*.js
cat films/ORDER.TXT > "$OUT/films/list.txt"
echo "The page is in $OUT"
