# WebVM

A vertex model for tissue mechanics that runs in the browser. The engine is C++ compiled to WebAssembly. It is built on the core of AJM (Rastko Sknepnek, University of Dundee).

**Status:** the engine and the web page work. The page is not on the web yet; you can run it on your own computer.

## What it does

- Makes periodic tissues, and open ones with a free edge, from the number of cells and their mean area.
- Area and perimeter elasticity with an independent preferred area A0 and target shape index p0 = P0/√A0.
- Overdamped dynamics, with optional noise.
- Self-propelled cells: each one pushes itself along a direction that turns at random.
- T1 transitions by flipping a junction, never at the outline of an open tissue.
- Wounds that close or gape, with an optional purse string around them.
- Changes by hand, also while the simulation runs: cut, divide, remove, grow, shrink, fuse and add cells, and push a junction through a T1.
- Cells coloured by shape, area, perimeter, pressure, shear stress, energy, speed, direction of the push or number of sides; junctions by tension or length. Arrows for pushes and velocities.
- Graphs of energy, shape, neighbour exchanges, displacement of cells and area of wounds.
- Examples with a guide: free exploration, stiff and floppy tissues, crawling cells, anatomy of a T1, cutting and healing.

Still to come: nematic activity with myosin, several cell types, and pages that explain the model.

## Running the page

```bash
python3 -m http.server -d web 8000
```

Then open <http://localhost:8000>. Any web server will do, but opening `web/index.html` as a file does not work, because browsers do not load modules that way. The compiled engine is part of the repository, so this needs no build.

## Layout

| Folder | Contents |
|---|---|
| `engine/src` | The engine. Knows nothing about browsers and has no dependencies |
| `engine/bindings` | Its JavaScript interface |
| `engine/tests` | Tests, run natively and as WebAssembly |
| `web` | The page: plain JavaScript modules, no framework and no build step. `web/engine` holds the compiled engine |
| `tools` | Scripts to build the engine for the page, to run all tests and to compare with AJM |
| `docs` | [How the engine works](docs/engine.md), [how the page works](docs/web-page.md) and [how the engine differs from AJM](docs/ajm-differences.md) |

## Building and testing

You need CMake 3.16, a C++17 compiler and Emscripten. With Emscripten activated (`source emsdk_env.sh`), this compiles the engine and puts it into `web/engine`:

```bash
tools/build_web.sh
```

This builds the native and the WebAssembly version, runs the tests in both, and checks that they end a run in the same state and that `web/engine` is up to date:

```bash
tools/test_all.sh
```

To compare with AJM, using an existing build of its Python module:

```bash
python3 tools/compare_with_ajm.py <folder with ajm.so> build/export_case
```

## Licence

MIT. See [LICENSE](LICENSE).
