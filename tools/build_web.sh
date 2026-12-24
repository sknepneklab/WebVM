#!/bin/bash
# Compiles the engine and puts it where the web page looks for it.
# Needs CMake and Emscripten (source emsdk_env.sh first).

set -euo pipefail
cd "$(dirname "$0")/.."
emcmake cmake -S . -B build-wasm > /dev/null
cmake --build build-wasm --target webvm_module -j "${JOBS:-8}"
mkdir -p web/engine
cp build-wasm/webvm.mjs build-wasm/webvm.wasm web/engine/
echo "web/ is ready. To see it: python3 -m http.server -d web 8000"
