# The web page

Plain JavaScript modules in `web/`, served as they are. There is no framework and no build step; only the engine is compiled (`tools/build_web.sh`). The style follows WebABP.

## How the parts work together

The engine runs in a Web Worker, so the page stays responsive however large the tissue is. The page sends commands and gets a frame back: positions, the values used for colouring, and the connectivity if it has changed. The worker waits until a frame is on screen before it goes on.

| File in `web/js` | Task |
|---|---|
| `app.js` | The state of the page: scene, selection, tool, history. Everything else talks to this |
| `worker.js`, `engine-client.js`, `analysis.js` | The engine's side, the page's side of the messages, and the displacement of cells |
| `scene.js` | All settings, their defaults and limits. Exported files have this format too |
| `view/` | Drawing: WebGL for cells and junctions, a second canvas on top for marks and tools |
| `tools/` | The tools in the toolbar |
| `ui/` | Panels, legends, graphs, icons |
| `experiments/` | The driven T1 |
| `main.js` | Puts the page together: top bar, toolbar, cards, keys |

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

The card of the selection has the same actions for all selected cells. Other keys: Space runs and pauses, the full stop makes a few steps, 0 shows the whole tissue, Delete removes selected cells or cuts a selected junction, Escape gives up a stroke, then the tool, then the selection.

Removing, growing and flipping take time, so they need a running simulation. The other changes happen at once.

## Adding things

- **A tool:** write an object like those in `tools/` and add it to the list in `tools/index.js`, where its parts are described.
- **An example:** copy a file in `web/examples`, change it and add it to `examples/index.js`. It contains the settings that differ from the defaults and the text of the guide.
- **A setting:** add its default and limits to `scene.js`, a control to `ui/panels.js`, and pass it on in `applySettings` in `worker.js`.
- **A quantity for colouring:** compute it in `snapshot.cpp` in the engine, and describe its name, unit and colours in `view/colour.js`.
- **Arrows:** `cell_vectors` in `snapshot.cpp` computes them, and `#drawArrows` in `view/viewer.js` draws them.
- **A graph:** add it to `GRAPHS` in `ui/graphs.js`.
