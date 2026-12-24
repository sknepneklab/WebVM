# The engine

## Model

The energy of a tissue is

E = Σ [ k_A (A − A0)² + k_P (P − P0)² ]

summed over cells, with area A and perimeter P. There are no factors ½. The preferred perimeter is set through the target shape index p0 = P0/√A0.

A0 does not have to equal the mean cell area. In a periodic box, a mismatch puts the whole tissue under pressure or tension that it cannot relax. An open tissue can relax it by growing or shrinking. What decides whether a confined tissue is rigid is P0 compared with the area the cells really have, P0/√(mean A). The transition is near 3.81; a regular hexagon has 3.722.

Vertices move by ζ dr/dt = −∂E/∂r + push + noise, integrated with the Euler method. The unit of length is free. The builders make cells of the area you ask for.

A wound has no energy. Its margin feels only the cells behind it, and a line tension if one is set (`margin` force, parameter `wound`). The outline of an open tissue can have its own (`outline`).

**Signs.** A positive junction tension pulls the two ends together. Stress is positive if tensile, pressure is −½ of its trace.

## Self-propulsion

Every cell has a direction n, a unit vector, and pushes itself with the force f n. The push is shared equally by the vertices of the cell, so a vertex with cells c around it feels Σ f n_c / N_c, where N_c is the number of vertices of cell c. The angle of n diffuses: ⟨Δθ²⟩ = 2 Dr t, and the correlation of n with its earlier value decays as exp(−Dr t).

A periodic tissue has two vertices per cell. If all cells push the same way, it therefore moves with the speed v0 = f/(2ζ). The page has v0 as its setting. An open tissue has a few more vertices per cell and is a little slower.

- Directions are random at the start. They depend on the seed but do not use up random numbers of the noise, so a passive run is not affected by them.
- Daughters keep the direction of their parent. Fused cells get the mean direction of the cells they were made of. A new cell gets a random one.
- Wounds and cells that are being removed do not push.
- The push does not derive from an energy, and it is not part of the junction tensions or the cell stresses.

With k_A = k_P = 1, A0 = 1 and p0 = 3.6, a tissue of 200 cells is rigid without a push. With Dr = 0.5 its cells stayed in their cages at v0 = 0.2 and moved freely at 0.6: after 400 time units, the mean square displacement was 0.08 and 4.5 cell areas. At v0 = 0.6 it was 0.5 for Dr = 2 and 16 for Dr = 0.1. These are means over six random tissues, and the order was the same in each of them. A time step of 0.005 instead of 0.02 gave the same picture in three of them.

With a strong push a time step of 0.02 can be too long. At v0 around 1 cells begin to fold, most of all at the edge of an open tissue.

## Rules for the connectivity

- **T1.** A junction shorter than `min_length` flips: it turns by 90° about its midpoint and gets `new_length`. There is no intermediate fourfold vertex. A flip is refused if an end lies on the outline, if an end does not have exactly three junctions, if a cell next to it would be left with fewer than three corners, or if the two cells that would meet already share a junction.
- **Counting flips.** While four cells almost meet in a point, a junction can flip back and forth many times. `flips` counts all of them, `lastingFlips` only those that led to new contacts.
- **Ablation.** Cutting a junction destroys the cells on both sides of it. Neighbouring cuts join into one wound. A cut at the outline of an open tissue moves the outline in. A cut is refused if it would split the tissue, leave cells hanging loose or wrap around the box. A periodic tissue keeps at least 12 cells.
- **Fusion.** Turns two or more cells into one. Its A0 is the sum of theirs; its P0 is the sum less twice the length of the junctions that vanish, as in AJM. Its p0 is therefore higher than theirs: two regular hexagons with p0 = 3.7 make a cell with p0 ≈ 4.4, which is floppy.
- **Division.** Cuts a cell in two along a line, by default through its centre and across its long axis. The daughters share its A0 in proportion to their areas and get the p0 of their type. They can grow to the size of their parent.
- **Removal.** The cell shrinks and its neighbours close the gap, without a wound. Its short sides flip at twice `min_length`, and it never gains sides. The last triangle becomes a vertex.
- **New cells** can be attached to a junction at the outline of an open tissue.
- **Wound closing.** The margin loses sides by ordinary flips. A wound narrower than about 1.5 `min_length` is zipped up from its sharpest corner until a triangle is left, which shrinks to a vertex.
- **Extrusion** of cells that have shrunk to a tiny triangle is off by default.

A wound closes if the tissue is crowded (A0 above the mean area), or if a purse string is strong enough and the tissue soft enough. In a tense periodic tissue it gapes instead. After seven of 200 cells were ablated (A0 = 1, no noise), a purse string of 1.5 closed the wound at p0 = 3.75 but not at p0 = 3.4, in each of six random tissues. In one of them, at p0 = 3.4, a stronger purse string made the wound smaller, but it stayed open even at 4: the cells at its edge have to change neighbours to close it, and in a stiff tissue they come to rest before they do.

## Growth and driven junctions

Not part of the energy, but steered from outside:

- **Growth.** Every cell has a size, a multiple of its type's A0, and a goal. The size moves to the goal at the growth rate, and P0 follows so that p0 stays the same. A cell that is being removed has the goal zero. Because a tense tissue would hold it open, it also has to lose area at least at the growth rate.
- **Driven junction.** One junction at a time can be shortened at a steady speed until it flips and then lengthened until it holds by itself. All other vertices move freely.

## Constraints

The energy does not notice if a boundary runs through itself. Two constraints prevent it, by removing the part of the velocity that would break them:

- a junction that is not allowed to flip does not shrink below about `min_length`;
- a vertex does not come closer than about `min_length` to another side of the same cell, wound or outline.

A flip can leave a cell folded for a few steps. This undoes itself. `status().folded` counts cells and wounds that are folded at the moment. If it stays above zero, the cells are too soft for the model.

## When a run stops

`run(n)` returns the number of steps made. If that is less than n, `message()` gives the reason: the time step is too large, the noise is too strong for the time step, a force is not finite, or the outline has crossed itself. The time step is too large if the forces would move a vertex by more than 0.2 cell sizes in one step. Except when the outline has crossed itself, the tissue is left as it was before the step, so you can lower the time step and go on.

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
engine.setForce('propulsion', 'f', 0, 0.8);    // force per cell; v0 = f/(2 friction)
engine.setForce('propulsion', 'Dr', 0, 0.5);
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
- `create`, `setTarget`, `setForce`, `setFlips` and all changes by hand return an empty string, or the reason why they refused. If only a part could be done, they return an empty string and `message()` has a remark.
- Cell quantities: `area`, `perimeter`, `shape`, `pressure`, `shear`, `energy`, `speed`, `direction`, `sides`. Junction quantities: `length`, `tension`.
- `cellVectors(name)` gives x and y per cell for `direction` (the unit vector n) and `velocity`. Velocities and speeds are those of the cell centre, averaged over the last steps of `run`, at most ten.

Changes by hand. Cells and junctions are given by the ids in `cellId` and `junctionId`, and `ids` is an array:

| Function | Effect |
|---|---|
| `ablateJunction(id)`, `ablateCells(ids)` | Destroy cells and leave a wound |
| `removeCells(ids)` | Let cells shrink and leave |
| `divideCells(ids, grow)` | Divide across the long axis. With `grow`, daughters grow to the size of their parent |
| `divideCellAlong(id, x, y, dx, dy, grow)` | Divide along the line through (x, y) with direction (dx, dy) |
| `resizeCells(ids, factor)` | Multiply the preferred area, reached at the growth rate |
| `setGrowthRate(rate)` | In units of A0 per unit time |
| `fuseCells(ids)`, `fuseAcross(junction)` | Turn cells into one |
| `addCell(junction)` | Attach a cell to the edge of an open tissue |
| `driveJunction(id, speed)`, `releaseJunction()`, `drivenJunction()` | Push a junction through a T1, let it go, ask how far it is |

## Adding a force

1. Derive a class from `Force` ([force.hpp](../engine/src/force.hpp)) and implement `add_forces`, `add_stress` and `energy`. Variables of its own, such as myosin, go forward in `advance`. [force_propulsion.cpp](../engine/src/force_propulsion.cpp) is a short example.
2. Register its name in `ForceCompute::add` and switch it on in the constructor of `Simulation`.
3. Add the file to `CMakeLists.txt`.
4. If it derives from an energy, add it to `prepare` in `test_mechanics.cpp`. The tests then check its forces and stresses against the energy.
