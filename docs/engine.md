# The engine

## Model

The energy of a tissue is

E = Σ [ k_A (A − A0)² + k_P (P − P0)² ]

summed over cells, with area A and perimeter P. There are no factors ½. The preferred perimeter is set through the target shape index p0 = P0/√A0.

A0 does not have to equal the mean cell area. In a periodic box, a mismatch puts the whole tissue under pressure or tension that it cannot relax. An open tissue can relax it by growing or shrinking. What decides whether a confined tissue is rigid is P0 compared with the area the cells really have, P0/√(mean A). The transition is near 3.81; a regular hexagon has 3.722.

Vertices move by ζ dr/dt = −∂E/∂r + noise, integrated with the Euler method. The unit of length is free. The builders make cells of the area you ask for.

A wound has no energy. Its margin feels only the cells behind it, and a line tension if one is set (`margin` force, parameter `wound`). The outline of an open tissue can have its own (`outline`).

**Signs.** A positive junction tension pulls the two ends together. Stress is positive if tensile, pressure is −½ of its trace.

## Rules for the connectivity

- **T1.** A junction shorter than `min_length` flips: it turns by 90° about its midpoint and gets `new_length`. There is no intermediate fourfold vertex. A flip is refused if an end lies on the outline, if an end does not have exactly three junctions, if a cell next to it would be left with fewer than three corners, or if the two cells that would meet already share a junction.
- **Counting flips.** While four cells almost meet in a point, a junction can flip back and forth many times. `flips` counts all of them, `lastingFlips` only those that led to new contacts.
- **Ablation.** Cutting a junction destroys the cells on both sides of it. Neighbouring cuts join into one wound. Cells at the outline cannot be ablated, and a cut is refused if it would leave cells hanging loose or wrap around the box.
- **Fusion.** Removes a junction and keeps one large cell. Its A0 is the sum of the two; its P0 is the sum less twice the length of the lost junction.
- **Wound closing.** The margin loses sides by ordinary flips. A wound narrower than about 1.5 `min_length` is zipped up from its sharpest corner until a triangle is left, which shrinks to a vertex.
- **Extrusion** of cells that have shrunk to a tiny triangle is off by default.

A wound closes if the tissue is crowded (A0 above the mean area) or if a purse string is strong enough. In a tense periodic tissue it gapes instead.

## Constraints

The energy does not notice if a boundary runs through itself. Two constraints prevent it, by removing the part of the velocity that would break them:

- a junction that is not allowed to flip does not shrink below about `min_length`;
- a vertex does not come closer than about `min_length` to another side of the same cell, wound or outline.

A flip can leave a cell folded for a few steps. This undoes itself. `status().folded` counts cells and wounds that are folded at the moment. If it stays above zero, the cells are too soft for the model.

## When a run stops

`run(n)` returns the number of steps made. If that is less than n, `message()` gives the reason: the time step is too large, a force is not finite, or the outline has crossed itself. In the first two cases the tissue is left as it was before the step, so you can lower the time step and go on.

## JavaScript interface

```js
import createWebVM from './webvm.mjs';
const { Engine } = await createWebVM();
const engine = new Engine();

engine.create({ boundary: 'periodic', cells: 400, cellArea: 1, seed: 1 });
engine.setTarget(0, 1.0, 3.7);                 // cell type, A0, p0
engine.setForce('area', 'k', 0, 1.0);          // force, parameter, cell type, value
engine.setForce('perimeter', 'k', 0, 1.0);
engine.setForce('margin', 'wound', 0, 0.5);
engine.setDynamics(0.01, 1.0, 0.0);            // time step, friction, noise
engine.run(100);

const { cellStart, cellVertices } = engine.connectivity();
const xy = engine.positions();
const tension = engine.junctionValues('tension');
```

- `create` also takes `aspect`, `lattice` (`random`, `hexagonal`), `shape` for open tissues (`disc`, `rectangle`) and `relax`. A periodic hexagonal tissue gets the nearest number of cells that fits.
- Creating a tissue resets A0, p0 and the flip lengths, but keeps the stiffnesses and the time step.
- Arrays are views of the engine's memory, valid until the next call. Copy them to keep them.
- `connectivity()` changes only when `connectivityVersion()` does.
- `create`, `setTarget`, `setForce`, `setFlips` and the three cutting functions return an empty string, or the reason why they refused.
- Cell quantities: `area`, `perimeter`, `shape`, `pressure`, `shear`, `energy`, `sides`. Junction quantities: `length`, `tension`.

## Adding a force

1. Derive a class from `Force` ([force.hpp](../engine/src/force.hpp)) and implement `add_forces`, `add_stress` and `energy`. Variables of its own, such as myosin, go forward in `advance`.
2. Register its name in `ForceCompute::add` and switch it on in the constructor of `Simulation`.
3. Add the file to `CMakeLists.txt`.
4. If it derives from an energy, add it to `prepare` in `test_mechanics.cpp`. The tests then check its forces and stresses against the energy.
