#!/bin/bash
# Builds the engine natively and for WebAssembly, runs the same tests in both,
# and checks that the two end a run in the same state.
#
# Needs CMake, a C++17 compiler, and Emscripten (source emsdk_env.sh first).

set -euo pipefail
cd "$(dirname "$0")/.."
jobs=${JOBS:-8}

cmake -S . -B build > /dev/null
cmake --build build -j "$jobs"
ctest --test-dir build -j "$jobs" --output-on-failure

emcmake cmake -S . -B build-wasm > /dev/null
cmake --build build-wasm -j "$jobs"
ctest --test-dir build-wasm -j "$jobs" --output-on-failure

cases=$(mktemp -d "${TMPDIR:-/tmp}/webvm.XXXXXX")
trap 'rm -r "$cases"' EXIT
./build/export_case periodic 200 1 1 1000 webvm "$cases/periodic.json"
./build/export_case open 200 2 1 1000 webvm "$cases/open.json"
node engine/tests/test_module.mjs build-wasm/webvm.mjs "$cases/periodic.json" "$cases/open.json"
