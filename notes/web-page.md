# The web page

Plain JavaScript modules in `docs/`, served as they are. There is no framework and no build step; only the engine is compiled (`tools/build_web.sh`). The style follows WebABP.

## How the parts work together

The engine runs in a Web Worker, so the page stays responsive however large the tissue is. The page sends commands and gets a frame back: positions, the values used for colouring, and the connectivity if it has changed. The worker waits until a frame is on screen before it goes on.

| File in `docs/js` | Task |
|---|---|
| `app.js` | The state of the page: scene, selection, tool, history. Everything else talks to this |
| `worker.js`, `engine-client.js`, `analysis.js` | The engine's side, the page's side of the messages, and the statistics: displacement of cells, elongation of a region, order of cell shapes |
| `order.js` | The order of cell shapes, for the page and the worker |
| `box.js` | The periodic box, which may be tilted |
| `scene.js` | All settings, their defaults and limits. Exported files have this format too |
| `ajm.js`, `samos.js` | The tissue as a JSON file for AJM or SAMoS and the Python script to run it |
| `view/` | Drawing: WebGL for cells and junctions, a second canvas on top for marks and tools. `fields.js` draws the flow, the bars and the stars |
| `tools/` | The tools in the toolbar |
| `ui/` | Panels, legends, graphs, icons |
| `experiments/` | The driven T1, the curves and moduli of sheared tissue, and the energy at rest in both models |
| `main.js` | Puts the page together: top bar, toolbar, cards, keys |

## GitHub Pages

GitHub serves the folder `docs` of the branch `main` at <https://sknepneklab.github.io/WebVM/>. The folder has this name because Pages can serve only the whole repository or `docs`. The empty file `.nojekyll` makes GitHub serve the files unchanged.

- Every push to `main` updates the site, usually within a few minutes. Browsers may keep old files for up to ten minutes.
- GitHub does not compile anything. After a change of the engine, run `tools/build_web.sh` and commit `docs/engine` too.
- All paths in the page have to be relative, because the site is in the folder `/WebVM/`. GitHub tells upper and lower case apart, macOS usually does not.
- The engine runs in one thread. Threads that share memory need HTTP headers that Pages cannot send.

## Tools

| Tool | Key | Click | Drag |
|---|---|---|---|
| Select and move | V | Select a cell or junction; Shift adds cells | Move the picture |
| Select a region | L | Select a cell | Draw a loop around cells |
| Cut (ablate) | C | Destroy a cell, or both cells at a junction | Destroy all cells on the line |
| Divide | D | Across the long axis | Along the line |
| Remove | R | One cell | All cells touched |
| Grow or shrink | G | Grow; Shift shrinks | |
| Fuse two cells | U | On a junction | |
| Flip a junction | F | Push it through a T1 | |
| Add a cell | A | At the edge of an open tissue | |

The card of the selection has the same actions for all selected cells. It also makes cells active or passive. Other keys: Space runs and pauses, the full stop makes a few steps, 0 shows the whole tissue, Delete removes selected cells or cuts a selected junction, Escape gives up a stroke, then the tool, then the selection.

Removing, growing and flipping take time, so they need a running simulation. The other changes happen at once.

## What moves

The first setting on the Tissue tab says what moves, the vertices or the cell centres (`model.moves` in a scene). It acts at once on the tissue on screen, so the two can be compared from the same start. Whatever makes no sense for moving centres is hidden or refused with a reason: `#clash` in `app.js` has the rules for settings, `available` of a tool those for tools, and `readScene` checks files. An open tissue always has moving vertices.

`experiments/rest.js` measures the energy at rest against p0 in both models. The worker relaxes 162 small tissues of its own for this, one after the other, so the page stays responsive and the tissue on screen does not change. Each gets up to 10000 iterations without a break; with 3000 some vertex tissues are not at rest yet at p0 = 4.2. The graph shows every tissue, because between p0 = 3.85 and 4 they differ (see [the notes on the engine](engine.md#moving-cell-centres)).

## Shear

The Tissue tab has the controls, and `experiments/shear.js` the records. A curve of stress against strain ends when the tissue or its settings change, and the last three stay in the graph. *Measure over many frequencies* goes through 13 frequencies from fast to slow. It moves on once the moduli change by less than 0.05% from one cycle to the next. The lines in the graph are the theory for a honeycomb and are shown only where it holds.

In step-by-step shear there is no time. The status bar and the graphs then show the strain in its place.

## Order of the cell shapes

The Display tab shows the order of every cell as a star with p legs, as in Fig. 1 of Happel, Oberschelp et al. All stars are equally large and turned by ϑ_p. They fade as q_p goes from 1 to 0, on a scale that never changes. The slider averages over circles. The colours for the five p follow the paper, but are a little darker or shifted, so that they can be told apart on both backgrounds and by colour-blind readers. They are in `app.css` and again in `view/colour.js`.

Everything below runs only while the order is shown, except for the means of q_p, which the graph keeps from the start:

- **Distribution.** All cells at all times since the start of the measurement. It is smoothed with Gaussians of at most 0.04 width, and folded back at 0 and 1.
- **Mean and standard deviation** over the same cells and times.
- **q₆ against q₂** for the cells at this moment, with a test for independence: the distance correlation and the share of 199 random pairings in which it is at least as large. Tissues above 1000 cells are sampled.
- **Averages over circles**, averaged over time too. They take long in large tissues, so the worker spends at most about a tenth of its time on them.

The table of cells on the Export tab has q_p and the direction in degrees for all five p.

## Going on with AJM

The Export tab saves the tissue as it is now as a JSON file, and a Python script. The script reads the file and sets up the same model in AJM: forces, friction, myosin and T1s, converted to AJM's units. The tissue includes cell types, fixed vertices, the preferred area and perimeter of every cell, its direction, and the myosin of every side. With both files in one folder:

```bash
PYTHONPATH=<AJM>/build python3 vertex-model-streak-ajm-run-t0.0.py --time 100 --every 5 --output results
```

The results are VTP files for ParaView and JSON files, which AJM and AJMAnalysis read. AJM prints warnings that `use_cell_type` overrides what was read from the file. This is intended: the stiffnesses come from the script, and the rest is not affected.

A sheared tissue goes on being sheared, except with wet friction and in step-by-step shear. The script then says so.

The page and the script list what AJM does differently for the tissue at hand. [How WebVM differs from AJM](ajm-differences.md) has the details and the checks. A script with viscous stress in the feedback stops if AJM is too old to know the option `myosin_stress`.

## Going on with SAMoS

If the cell centres move, the Export tab writes the same two files for SAMoS and its Python module:

```bash
PYTHONPATH=<SAMoS>/python python3 vertex-model-centres-samos-run-t400.0.py --time 100 --every 5 --output results
```

The JSON file has the centres, directions and preferred areas. The script sets up the energy, the repulsion, the push, friction and noise. Active stress is left out, and all cells get the same P0. `tools/test_samos_export.py` runs exported files and compares: after 350 to 1000 steps without random numbers the centres differed by less than 1e-11.

## Adding things

- **A tool:** write an object like those in `tools/` and add it to the list in `tools/index.js`, where its parts are described.
- **An example:** copy a file in `docs/examples`, change it and add it to `examples/index.js`. It contains the settings that differ from the defaults and the text of the guide.
- **A setting:** add its default and limits to `scene.js`, a control to `ui/panels.js`, and pass it on in `applySettings` in `worker.js`. If it changes the model, `ajm.js` and `samos.js` have to know about it too.
- **A quantity for colouring:** compute it in `snapshot.cpp` in the engine, and describe its name, unit and colours in `view/colour.js`.
- **Arrows:** `cell_vectors` in `snapshot.cpp` computes them, and `#drawArrows` in `view/viewer.js` draws them.
- **Bars for a tensor:** compute it in `Snapshot::tensors` in the engine, and add its name to `TENSORS` in `view/fields.js` and to `scene.js`.
- **A graph:** add it to `GRAPHS` in `ui/graphs.js`.
