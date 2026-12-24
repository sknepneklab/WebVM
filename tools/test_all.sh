#!/bin/bash
# Builds the engine natively and for WebAssembly, runs the same tests in both,
# and checks that the two end a run in the same state. The two versions are
# built and tested at the same time.
#
# Needs CMake, a C++17 compiler, and Emscripten (source emsdk_env.sh first).

set -euo pipefail
cd "$(dirname "$0")/.."
jobs=$(( (${JOBS:-8} + 1) / 2 ))          # for each of the two

logs=$(mktemp -d "${TMPDIR:-/tmp}/webvm.XXXXXX")
trap 'rm -r "$logs"' EXIT

native() {
  cmake -S . -B build > /dev/null &&
  cmake --build build -j "$jobs" &&
  ctest --test-dir build -j "$jobs" --output-on-failure
}

web() {
  emcmake cmake -S . -B build-wasm > /dev/null &&
  cmake --build build-wasm -j "$jobs" &&
  ctest --test-dir build-wasm -j "$jobs" --output-on-failure
}

native > "$logs/native.txt" 2>&1 & native_job=$!
web > "$logs/web.txt" 2>&1 & web_job=$!
failed=0
wait "$native_job" || failed=1
echo "== native"; cat "$logs/native.txt"
wait "$web_job" || failed=1
echo "== WebAssembly"; cat "$logs/web.txt"
[ "$failed" = 0 ] || { echo "Some tests failed."; exit 1; }

./build/export_case periodic 200 1 1 1000 webvm "$logs/periodic.json"
./build/export_case open 200 2 1 1000 webvm "$logs/open.json"
./build/export_case streak 300 3 1 1000 webvm "$logs/streak.json"
node engine/tests/test_module.mjs build-wasm/webvm.mjs "$logs/periodic.json" "$logs/open.json" "$logs/streak.json"

# The page has its own copy of the module.
for file in webvm.mjs webvm.wasm; do
  cmp "build-wasm/$file" "docs/engine/$file" || { echo "docs/engine is out of date. Run tools/build_web.sh"; exit 1; }
done
echo "all checks passed"
