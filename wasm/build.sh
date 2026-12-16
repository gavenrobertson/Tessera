#!/bin/sh
# Builds the browser validator: site/wasm/tessera.js and tessera.wasm.
# Needs Emscripten (em++ on PATH, e.g. after `source emsdk_env.sh`).
set -eu
cd "$(dirname "$0")/.."
PUGI=build/_deps/pugixml-src
if [ ! -f "$PUGI/src/pugixml.cpp" ]; then
  PUGI=build-wasm/pugixml
  [ -d "$PUGI" ] || git clone --quiet --depth 1 --branch v1.14 https://github.com/zeux/pugixml.git "$PUGI"
fi
mkdir -p site/wasm
em++ -std=c++20 -Oz -flto -Wall -Wextra \
  -Iinclude -I"$PUGI/src" \
  src/cot.cpp "$PUGI/src/pugixml.cpp" wasm/tessera_wasm.cpp \
  -sMODULARIZE=1 -sEXPORT_NAME=createTessera -sENVIRONMENT=web \
  -sEXPORTED_FUNCTIONS=_tessera_validate -sEXPORTED_RUNTIME_METHODS=cwrap \
  -sALLOW_MEMORY_GROWTH=1 -sFILESYSTEM=0 \
  -o site/wasm/tessera.js
ls -l site/wasm
