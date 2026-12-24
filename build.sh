#!/bin/sh
# Rebuild docs/assets/astro.wasm. Needs WASI SDK 25:
#   WASI_SDK=/path/to/wasi-sdk-25.0-x86_64-linux ./build.sh
set -eu
cd "$(dirname "$0")"
: "${WASI_SDK:?set WASI_SDK to your wasi-sdk directory}"
"$WASI_SDK/bin/clang" --target=wasm32-unknown-wasi -O2 -DNO_SWE_GLP -Wl,--strip-all \
  -Iswisseph src/astro_wasm.c src/sepl_stubs.c swisseph/*.c -lm -o docs/assets/astro.wasm
