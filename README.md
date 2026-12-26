# WebVM

A vertex model for tissue mechanics that runs in the browser. The engine is C++ compiled to WebAssembly. It is built on the core of AJM (Rastko Sknepnek, University of Dundee).

**Try it:** <https://sknepneklab.github.io/WebVM/>. The simulation runs in your browser; nothing has to be installed.

## What it does

- Makes periodic tissues, and open ones with a free edge, from the number of cells and their mean area.
- Area and perimeter elasticity with an independent preferred area A0 and target shape index p0 = P0/√A0.
- Overdamped dynamics, with optional noise. Cells rub against a surface (dry friction) or against each other (wet friction).
- Self-propelled cells: each one pushes itself along a direction that turns at random.
- Active stress: each cell contracts or extends along an axis set by its shape or by its myosin.
- Myosin on the junctions, which can follow the stress.
- Two kinds of cells, active and passive. The active ones can form a crescent or be picked by hand. The outline of an open tissue can be held in place.
- T1 transitions by flipping a junction, never at the outline of an open tissue.
- Shear with Lees–Edwards boundary conditions: to and fro, at a steady rate, or step by step with the tissue at rest in between.
- Wounds that close or gape, with an optional purse string around them.
- Changes by hand, also while the simulation runs: cut, divide, remove, grow, shrink, fuse and add cells, and push a junction through a T1.
- Cells coloured by shape, area, perimeter, pressure, shear stress, energy, speed, direction of the push, myosin, spreading, rotation or number of sides; junctions by tension, length or myosin. Arrows for pushes and velocities.
- The flow of the tissue as arrows or moving tracers. Stress, strain and rates of deformation as bars.
- Graphs of energy, shape, neighbour exchanges, displacement of cells, area of wounds, elongation of the active cells, stress against strain, and the moduli G′ and G″ against the frequency.
- Examples with a guide: free exploration, stiff and floppy tissues, crawling cells, anatomy of a T1, small and large shear, cutting and healing, forming a streak.
- Export of the picture, of data as tables, and of the tissue together with a Python script to go on in AJM.

Still to come: cell types with their own mechanics, and pages that explain the model.

## Running the page on your own computer

```bash
python3 -m http.server -d docs 8000
```

Then open <http://localhost:8000>. Any web server will do, but opening `docs/index.html` as a file does not work, because browsers do not load modules that way. The compiled engine is part of the repository, so this needs no build.

## Layout

| Folder | Contents |
|---|---|
| `engine/src` | The engine. Knows nothing about browsers. Needs only the headers of Eigen |
| `engine/bindings` | Its JavaScript interface |
| `engine/tests` | Tests, run natively and as WebAssembly |
| `docs` | The page, as GitHub Pages serves it: plain JavaScript modules, no framework and no build step. `docs/engine` holds the compiled engine |
| `tools` | Scripts to build the engine for the page, to run all tests and to compare with AJM |
| `notes` | [How the engine works](notes/engine.md), [how the page works](notes/web-page.md) and [how the engine differs from AJM](notes/ajm-differences.md) |

## Building and testing

You need CMake 3.16, a C++17 compiler, the headers of [Eigen 3](https://eigen.tuxfamily.org) and Emscripten. If CMake does not find Eigen, pass `-DEIGEN3_INCLUDE_DIR=<folder>`. With Emscripten activated (`source emsdk_env.sh`), this compiles the engine and puts it into `docs/engine`:

```bash
tools/build_web.sh
```

This builds the native and the WebAssembly version, runs the tests in both, and checks that they end a run in the same state and that `docs/engine` is up to date:

```bash
tools/test_all.sh
```

To compare with AJM, using an existing build of its Python module:

```bash
PYTHONPATH=<AJM>/analysis/AJMAnalysis python3 tools/compare_with_ajm.py <folder with ajm.so> build/export_case
```

This also needs AJMAnalysis, for the statistics of deformation. To check that AJM can go on from what the page exports (needs Node too):

```bash
python3 tools/test_ajm_export.py <folder with ajm.so>
```

## Licence

MIT. See [LICENSE](LICENSE). The compiled engine contains parts of Eigen, which is under the [Mozilla Public License 2.0](https://www.mozilla.org/MPL/2.0/).
