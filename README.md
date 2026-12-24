# WebVM

A vertex model for tissue mechanics that runs in the browser. The engine is C++ compiled to WebAssembly. It is built on the core of AJM (Rastko Sknepnek, University of Dundee).

**Status:** the engine works and is tested. There is no web page yet.

## What the engine does

- Makes periodic tissues, and open ones with a free edge, from the number of cells and their mean area.
- Area and perimeter elasticity with an independent preferred area A0 and target shape index p0 = P0/√A0.
- Overdamped dynamics, with optional noise.
- T1 transitions by flipping a junction, never at the outline of an open tissue.
- Ablation of junctions and cells, wounds that close or gape, an optional purse string around them, and fusion of two cells.
- Forces, junction tensions, cell stresses and energies, handed to JavaScript as plain arrays.

Still to come: the web interface, self-propulsion, nematic activity with myosin, several cell types, and growing, dividing and adding cells.

## Layout

| Folder | Contents |
|---|---|
| `engine/src` | The engine. Knows nothing about browsers and has no dependencies |
| `engine/bindings` | Its JavaScript interface |
| `engine/tests` | Tests, run natively and as WebAssembly |
| `tools` | Scripts to run all tests and to compare with AJM |
| `docs` | [How the engine works](docs/engine.md) and [how it differs from AJM](docs/ajm-differences.md) |

## Building and testing

You need CMake 3.16, a C++17 compiler and Emscripten. With Emscripten activated (`source emsdk_env.sh`):

```bash
tools/test_all.sh
```

This builds both versions, runs the tests in both, and checks that they end a run in the same state. The files for a web page are `build-wasm/webvm.mjs` and `build-wasm/webvm.wasm`.

To compare with AJM, using an existing build of its Python module:

```bash
python3 tools/compare_with_ajm.py <folder with ajm.so> build/export_case
```

## Licence

Not decided yet. AJM's own files disagree: its `LICENSE` is MIT, while the source headers say GPL.
