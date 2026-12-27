# The engine

## Model

The energy of a tissue is

E = Σ [ k_A (A − A0)² + k_P (P − P0)² ]

summed over cells, with area A and perimeter P. There are no factors ½. The preferred perimeter is set through the target shape index p0 = P0/√A0.

A0 does not have to equal the mean cell area. In a periodic box, a mismatch puts the whole tissue under pressure or tension that it cannot relax. An open tissue can relax it by growing or shrinking. What decides whether a confined tissue is rigid is P0 compared with the area the cells really have, P0/√(mean A). The transition is near 3.81; a regular hexagon has 3.722.

Vertices move by ζ dr/dt = −∂E/∂r + push + noise, integrated with the Euler method. This is dry friction, with a surface that does not move. [Wet friction](#wet-friction) is the alternative. The unit of length is free. The builders make cells of the area you ask for.

A wound has no energy. Its margin feels only the cells behind it, and a line tension if one is set (`margin` force, parameter `wound`). The outline of an open tissue can have its own (`outline`).

**Signs.** A positive junction tension pulls the two ends together. Stress is positive if tensile, pressure is −½ of its trace.

## Moving cell centres

In a periodic tissue the centres of the cells can move instead of the vertices (`setModel('centres')`). This is the active vertex model of Barton, Henkes, Weijer and Sknepnek, [PLoS Comput. Biol. 13, e1005569 (2017)](https://doi.org/10.1371/journal.pcbi.1005569), also known as the self-propelled Voronoi model of Bi, Yang, Marchetti and Manning, [Phys. Rev. X 6, 021011 (2016)](https://doi.org/10.1103/PhysRevX.6.021011). Each cell is the Voronoi polygon of its centre, so a vertex is the centre of the circle through the centres of its three cells. The energy, the tensions, the stresses and the mesh are those of the vertex model. The forces on the vertices are carried over to the centres with the chain rule:

F_c = Σ_v (∂r_v/∂r_c)ᵀ f_v + f n_c + noise, ζ dr_c/dt = F_c

- **Friction and push.** ζ is the friction of a whole cell, and the push acts on the centre. A tissue whose cells all push the same way moves with v0 = f/ζ, twice as fast as with vertices for the same f. The page allows for this, so v0 means the same in both models.
- **Neighbours.** After each step every junction is tested: if the circle through three centres contains the centre of the fourth cell, the junction has passed through length zero, and it flips. This is repeated until no junction has to flip. If a triangle has turned over, or a flip is impossible, all contacts are worked out from scratch. Cells keep their ids, and junctions that are still there keep theirs and their myosin. The lengths for T1s have no meaning here.
- **Close centres.** Nothing in the energy keeps two centres apart. If cells are soft and push hard, two can come very close, and since the force between them grows as one over their distance, the time step is then shortened: no centre moves by more than 0.05 cell sizes in one step. A step shorter than a hundredth of the time step is not taken, and the run stops. The force `repulsion` keeps centres apart, U = k/2 (range − r)² for r < range, as in the paper. It is off by default. With k = 5 and a range of 0.4 cell sizes the mean shape index changed by at most 0.015, for p0 between 3.6 and 4.0 and v0 up to 1.
- **Changing over.** A new tissue starts as a vertex model. When the centres take over, each cell becomes the Voronoi polygon of its centroid. Only right after `create` the polygons stay as they are, because the points they were made from are known. Vertices take over without any change.
- **What works.** Self-propulsion, active stress, myosin, noise, growth, division, removal, `relax`, flow and deformation. A removed cell shrinks and then vanishes at once, and its neighbours take its place.
- **What does not.** Open tissues, wounds, cutting, fusing, driven junctions, wet friction and shear are refused. A tissue keeps at least 16 cells.

**Rest.** Cells want an area and a perimeter: two conditions for each. There are four coordinates per cell if the vertices move, but only two if the centres do. Sussman and Merkel, [Soft Matter 14, 3397 (2018)](https://doi.org/10.1039/c7sm02127e), traced back to this balance that the model with centres has no unjamming transition at zero temperature. The example on the page shows it. With k_A = k_P = 1, nine tissues each of 100 and of 200 cells were relaxed for up to 30000 iterations. Those with an energy per cell below 1e-8 count as at zero:

| p0 | At zero, vertices (100, 200 cells) | At zero, centres | Median energy per cell, centres (100, 200 cells) |
|---|---|---|---|
| 3.85 | 4, 2 of 9 | none | 2.5e-5, 3.2e-5 |
| 3.9 | 6, 1 | none | 5.1e-6, 5.0e-6 |
| 3.95 | 5, 1 | none | 5.6e-6, 6.5e-6 |
| 4.0 to 4.2 | all | none | 1.1e-5 to 1.1e-4 |

At p0 = 3.6 both models keep about 0.04. Between 3.85 and 4 the vertex model depends on the tissue, and large tissues reach zero less often. The reason is cells with four sides. Their shape index cannot be below 4, that of a square, so each of them keeps some energy, at p0 = 3.9 about 0.002. In 35 of 36 tissues that were checked, the energy left was that of the four-sided cells they had, to within 6%. The other one kept 2.6e-6 without such a cell.

Without the area term (k_A = 0) there is one condition per cell, and four-sided cells can fulfil it by shrinking. Both models then reach zero from p0 = 3.85 on (five tissues of 100 cells).

**Checks.** `test_centres.cpp` compares forces and stresses with the energy and the polygons with a triangulation from scratch, also after many flips. `tools/compare_with_samos.py` starts SAMoS, the code of the paper, from the same centres. Positions, areas, perimeters, forces and stresses agreed to 1e-13, also after 500 steps with 65 changes of neighbours. In long runs with a push the mean shape index agreed to 0.001. The angle of the push spreads with ⟨Δθ²⟩ = ν t in SAMoS, so its `nu` is 2 Dr.

## Wet friction

Cells that rub against each other drag their neighbours along. The velocities v of the vertices then solve D v = F, where F are the forces and D collects four kinds of friction:

| Friction | Force | Between |
|---|---|---|
| surface, ζ | ζ v_i | every vertex and the surface |
| contact, ζ_c | ζ_c (V_c − V_d) | two cells that share a junction |
| side, ζ_s | ζ_s (v_i − v_j) | the two ends of a junction |
| shape, η | (η/n_c)(v_i − V_c) | a vertex and its cell |

V_c is the mean velocity of the n_c vertices of cell c. The model is that of AJM's integrator `rel_velocity_wet`, with the coefficients `gamma`, `zeta_cell`, `zeta_vertex` and `eta_shape`. They can differ between cell types. A junction gets the mean of its two cells for the contact, and for the side the mean over the cells at its two ends.

- Contact friction alone does not damp changes of shape that leave the mean velocity of a cell as it is. Such a run is refused.
- If nothing holds the tissue (no surface friction and no fixed vertex), the mean velocity of its vertices is zero and a net force has no effect.
- There is no noise. Random forces would have to be correlated between vertices.
- The smaller η is, the smaller the time step has to be.

**Viscous stress.** Friction between and inside cells gives each cell a stress, the derivative of half the dissipated power with respect to a velocity gradient, divided by the area. It is AJM's `rayleigh` stress, but only its symmetric part. It is not part of `stress`. With `inMyosin`, the myosin feels the sum of both, as with `full_stress` in AJM.

**Solver.** D depends on the connectivity but not on positions. The equations are solved by conjugate gradients to a relative error of 1e-10. The preconditioner is a sparse factorisation of a larger but much sparser matrix, in which the mean velocities of the cells are unknowns of their own. It is kept while the connectivity stays the same, and for a few T1s longer. For 2000 cells with about one flip per step, a step takes about 10 ms in the browser, against 2 ms with dry friction.

## Self-propulsion

Every cell has a direction n, a unit vector, and pushes itself with the force f n. The push is shared equally by the vertices of the cell, so a vertex with cells c around it feels Σ f n_c / N_c, where N_c is the number of vertices of cell c. The angle of n diffuses: ⟨Δθ²⟩ = 2 Dr t, and the correlation of n with its earlier value decays as exp(−Dr t).

A periodic tissue has two vertices per cell. If all cells push the same way, it therefore moves with the speed v0 = f/(2ζ). The page has v0 as its setting. An open tissue has a few more vertices per cell and is a little slower.

- Directions are random at the start. They depend on the seed but do not use up random numbers of the noise, so a passive run is not affected by them.
- Daughters keep the direction of their parent. Fused cells get the mean direction of the cells they were made of. A new cell gets a random one.
- Wounds and cells that are being removed do not push.
- The push does not derive from an energy, and it is not part of the junction tensions or the cell stresses.

With k_A = k_P = 1, A0 = 1 and p0 = 3.6, a tissue of 200 cells is rigid without a push. With Dr = 0.5 its cells stayed in their cages at v0 = 0.2 and moved freely at 0.6: after 400 time units, the mean square displacement was 0.08 and 4.5 cell areas. At v0 = 0.6 it was 0.5 for Dr = 2 and 16 for Dr = 0.1. These are means over six random tissues, and the order was the same in each of them. A time step of 0.005 instead of 0.02 gave the same picture in three of them.

With a strong push a time step of 0.02 can be too long. At v0 around 1 cells begin to fold, most of all at the edge of an open tissue.

## Active stress and myosin

Every cell carries the active stress

σ = −ζ Q, with Q = Σ w t t / Σ w − ½ I

summed over its sides, where t is the unit vector along a side. The weight w sets the axis of the cell: the length of the side (the axis is that of the cell shape), its myosin, or the product of both. With ζ < 0 a cell contracts along its axis, with ζ > 0 it extends. A side with cells c and d on its left and right passes ½ (σ_c − σ_d)·(e_z × l) on to each of its two ends, as for a pressure.

Each cell has its own myosin m on its own side of a junction. With the feedback on, it follows the stress:

dm/dt = (m0 (t·n)² − m)/τ

Here n is the axis along which the stress is most tensile. The stress is the mean over the cell and the cells of its type up to a number of neighbour shells away, two by default. It contains the elastic and the active part and, if you wish, the viscous one. After a flip the new side starts with the value that belongs to the stress of its cell just before the flip.

- Without the feedback, the myosin of a side stays as it is, and new sides still get the value above.
- At the start the myosin lies along x, m = m0 (t·x)², or it is m0/2 on every side.
- A cell without any weight, for example without myosin, has Q = 0.
- Cells that are being removed have no active stress.

**Cell types.** Type 0 is passive on the page, type 1 active. The engine takes any number of types, each with its own values for all parameters.

**Holding the outline.** The vertices on the outline of an open tissue can be kept where they are.

### The streak

A disc of 2000 cells with a held outline, k_A = 1, k_P = 0.1, p0 = 4.0, ζ = −1, τ = 20 and two shells, all with friction 1. The active cells form a crescent that is 9 cell sizes wide and 2.6 high (standard deviations of their positions). After 1000 time units it was higher than wide for 11 of 12 random tissues, with a width between 2.4 and 3.9 and a height between 3.9 and 4.9. In the other one it was still 4.6 wide and 3.9 high.

The example uses the seed with the straightest streak, 2.35 wide and 4.9 high. Runs of the same tissue with one thing changed:

| Change | Width | Height |
|---|---|---|
| None | 2.4 | 4.9 |
| No feedback | 8.4 | 3.1 |
| No T1s | 7.5 | 2.2 |
| ζ = +0.6 | 8.7 | 2.8 |
| Axis from the shape | 8.8 | 2.6 |
| Every cell follows only its own stress | 3.5 | 4.2 |
| Even myosin at the start | 6.3 | 4.4 |
| p0 = 3.7 | 5.2 | 2.5 |

These runs have a time step of 0.05. In one tissue a step of 0.02 gave the same streak; 0.1 is too long.

With wet friction only (ζ_c = 1, η = 3, viscous stress in the feedback) the flow goes up through the middle of the disc and back along both sides. At time 75 the fastest flow in the upper part of the disc, more than 8 cell sizes above the centre, was about 0.3 of the fastest anywhere. With dry friction it was 0.08 at time 60. After 300 time units four tissues had these streaks, with a time step of 0.1:

| Seed | Width | Height |
|---|---|---|
| 1 | 3.1 | 5.0 |
| 2 | 2.7 | 5.2 |
| 3 | 2.5 | 4.8 |
| 11 | 4.2 | 4.5, bent |

The example uses seed 3 for this.

## Flow and deformation

**Flow.** Cells jiggle much faster than the tissue flows. Every cell keeps a running mean of its velocity, over a time set by `setMemory`. The velocity at a point is the mean over the cells around it with Gaussian weights. The divergence and the rotation come from the exact gradient of that field.

**Deformation.** A tissue changes its shape because its cells do, or because they change neighbours. The statistics of Graner et al. (Eur. Phys. J. E 25, 349, 2008) tell both apart by following the links between the centres of neighbouring cells. The engine compares states of the tissue one time unit apart and gives for each cell, or for squares with several cells, the strain U of the links, their total rate of deformation V and the part P of it that is due to changes of neighbours. Approximately V = dU/dt + P. For a group of cells that turns or deforms a lot, the two sides can differ by 10 to 20 per cent. [graner.hpp](../engine/src/graner.hpp) has the formulas.

`deformation(activeOnly)` gives the sums over time since `startMeasuring()`.

## Order of the cell shapes

How much does a cell look like a line, a triangle, a square, a pentagon or a hexagon, and which way does it point? The engine follows Happel, Oberschelp et al., [eLife 14, RP105680 (2025)](https://doi.org/10.7554/eLife.105680). They take the irreducible parts of the Minkowski tensors of the outline, one complex number for each p from 2 to 6:

- ψ_p = Σ ℓ exp(ipθ) over the sides, with the length ℓ and the angle θ of the outward normal (their Eq. 6, without the factor 1/2π);
- the strength q_p = |ψ_p| / Σ ℓ, between 0 and 1;
- the direction ϑ_p = (arg ψ_p + π)/p (Eq. 7). For a regular polygon it points to a corner, for p = 2 along the longer axis.

The average Q_p over a circle is the mean of q_p exp(ipϑ_p) over the cells whose centres lie in it (Eq. 11). Radii are in units of the cell radius √(⟨A⟩/π). `orderDecay` measures the mean of |Q_p| over a grid of circles, for radii from 2 up to half the width of the tissue. The grid has the spacing of a cell radius as in the paper, but at most 1000 points, so it is coarser in tissues with more than about 300 cells. Around open tissues and in wounds only points inside cells count.

The paper also discusses the order γ_p, which is computed from the vertices. It argues against it, because γ_p jumps when a short side appears. It is not implemented here.

**Checks.** `test_order.cpp` compares with regular polygons, with a rectangle and with the irregular polygon in Fig. 4 of the paper. It also compares the averages with a direct sum over all cells and copies, in periodic, open and sheared tissues. `tools/compare_order.mjs` repeats the paper's simulations with the active vertex model (Figs. 8 and 9). With three tissues of 100 cells for each of 16 settings, the means differ from the values read off the colours of Fig. 8 by at most 0.02 for q₂ and 0.06 for q₆. The largest difference is at p0 = 3.5 and v0 = 0.1. There the cells do not change neighbours, so the result depends on the tissue at the start, and the paper starts from a different one.

## Shear

A periodic box can be sheared (Lees–Edwards boundary conditions). With the strain γ it repeats itself along (Lx, 0) and (γ Ly, Ly). A strain of Lx/Ly gives the same box again, so `Box` keeps the strain and works with the smallest tilt. Distances are those to the nearest copy, also for a strongly tilted box.

A step first shears the box and all vertices, x → x + δγ y. Then the vertices move by the forces as usual, and junctions flip. Friction with the surface is therefore friction with a surface that is sheared as well. Friction between and inside cells also resists the shear itself. Velocities, flow and displacements are relative to the shear.

The shear stress is the mean of the cell stresses by area. Without friction between cells it is dE/dγ divided by the area of the box.

| Mode | Strain | What is measured |
|---|---|---|
| `oscillating` | γ0 sin(2πt/T) | G′ and G″ of every full cycle, from the stress at 40 instants |
| `steady` | grows at a constant rate | the stress |
| `quasistatic` | grows in steps, with the tissue at rest after each | stress and energy of the states at rest |

**Oscillating.** The time step is shortened so that a cycle has a multiple of 40 steps. `change` is the difference between the moduli of the last two cycles. If the strain is small, a honeycomb whose cells pull on their junctions is a standard linear solid. With area A, perimeter P, side ℓ and T = 2 k_P (P − P0):

G′ → T P/(4A) at low and 3 T P/(8A) at high frequency, with the relaxation time ζℓ/(6T).

Friction ζ_c between neighbours adds the viscosity (√3/2) ζ_c. With a time step of 0.02 the moduli agree with this to 2.5%, and the difference is proportional to the time step.

**Quasi-static.** `run(n)` makes n iterations of the FIRE method towards the state at rest, and the clock is the strain. A state is at rest once the forces are below 1e-6 in units of stiffness times cell size. After 4000 iterations it goes on anyway and counts the state in `givenUp`. This happens in tissues that are nearly fluid. Two rules make it converge:

- A junction flips at most twice in one strain step. Otherwise it could flip back and forth for ever where four cells meet in a point. After that the constraints hold it, and their force does not count.
- Vertices at short junctions under tension are given a larger mass.

There is no time in this mode, so cells cannot be removed, junctions cannot be driven, and self-propulsion is refused.

With k_A = 0 and k_P = 1, the mean stress between strains of 2 and 4 was 0.47 at p0 = 3.6, 0.26 at 3.8, 0.13 at 3.9, 0.07 at 4.0 and below 0.01 at 4.1 (200 cells, steps of 0.01, two tissues each). It vanishes near p0 = 4.03, as Huang et al. found (Phys. Rev. Lett. 128, 178001).

Strongly sheared tissue has short junctions under high tension, which need a small time step. With k_A = k_P = 1, p0 = 3.6 and a rate of 0.3, a time step of 0.02 was too long from a strain of 3 on, and 0.01 was short enough.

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
engine.setModel('vertices');                   // or 'centres'
engine.setTarget(0, 1.0, 3.7);                 // cell type, A0, p0
engine.setForce('area', 'k', 0, 1.0);          // force, parameter, cell type, value
engine.setForce('perimeter', 'k', 0, 1.0);
engine.setForce('margin', 'wound', 0, 0.5);
engine.setForce('propulsion', 'f', 0, 0.8);    // force per cell; v0 = f/(2 friction), or f/friction if the centres move
engine.setForce('propulsion', 'Dr', 0, 0.5);
engine.setForce('nematic', 'zeta', 1, -1.0);   // active stress of cells of type 1
engine.setDynamics(0.01, 1.0, 0.0);            // time step, friction, noise
engine.setWet({ enabled: true, contact: 1, side: 0, shape: 1, inMyosin: true });     // the friction above is then that with the surface
engine.run(100);

const { cellStart, cellVertices } = engine.connectivity();
const xy = engine.positions();
const tension = engine.junctionValues('tension');
```

- `create` also takes `aspect`, `lattice` (`random`, `hexagonal`), `shape` for open tissues (`disc`, `rectangle`) and `relax`. A periodic hexagonal tissue gets the nearest number of cells that fits.
- Creating a tissue resets A0, p0 and the flip lengths, but keeps the stiffnesses and the time step.
- Arrays are views of the engine's memory, valid until the next call. Copy them to keep them.
- `connectivity()` changes only when `connectivityVersion()` does.
- `centres()` gives the centroids. If the centres of the cells move, `seeds()` gives the points that move; otherwise it is empty.
- `setForce('repulsion', …)` has the parameters `k` and `range`, a length. It acts only between moving centres.
- `create`, `setModel`, `setTarget`, `setForce`, `setWet`, `setFlips` and all changes by hand return an empty string, or the reason why they refused. If only a part could be done, they return an empty string and `message()` has a remark.
- Cell quantities: `area`, `perimeter`, `shape`, `pressure`, `shear`, `energy`, `speed`, `direction`, `sides`, `type`, `myosin`, `alignment` (how clear the axis of the active stress is, 0 to 1), `divergence`, `rotation`. Junction quantities: `length`, `tension`, `myosin` (the mean of both sides).
- `cellVectors(name)` gives x and y per cell for `direction` (the unit vector n) and `velocity`. Velocities and speeds are those of the cell centre, averaged over the last steps of `run`, at most ten.

For active cells, flow and deformation:

| Function | Effect |
|---|---|
| `setTypes(ids, type)` | Change the type of cells |
| `crescent(outer, inner, separation)` | Ids of the cells inside one circle and outside another, whose centre is further up. In units of the radius of the tissue |
| `holdOutline(on)` | Keep the outline of an open tissue in place |
| `setMyosin({ feedback, tau, shells, power })`, `setMostMyosin(type, m0)` | How myosin follows the stress |
| `startMyosin('x')`, `startMyosin('even')` | Give all sides their first myosin |
| `setMemory(time)`, `startMeasuring()` | Time over which flow and rates are averaged; start again from the present state |
| `flowGrid(spacing, width)` | Velocities on a grid |
| `tensors(name, size)` | `stress`, `active`, `viscous`, `strain`, `rate` or `rearrangement`, as x, y, xx, xy, yy, for squares of this size or, with 0, for each cell |
| `deformation(activeOnly)` | `total`, `rearranged` and `cells`, each as xx, xy, yy |
| `shapeOrder(radius)` | For each cell the real and the imaginary part of q_p exp(ipϑ_p), for p = 2 to 6. With a radius above 0 the average over the circle around its centre. NaN for wounds |
| `orderDecay()` | Rows of a radius and the mean of \|Q_p\| for p = 2 to 6 |

`state()` gives everything another program needs to go on, in full precision: `r` and `fixed` per vertex; `kind` (0 cell, 1 wound, 2 outside), `type`, `A0`, `P0` and `direction` per face; `start` and `vertices` as in `connectivity()`, but with vertices counted without gaps; `myosin` per side. `seed` has the centres that move, two numbers per face, or is empty.

For shear:

| Function | Effect |
|---|---|
| `setShear({ mode, amplitude, period, rate, step })` | `mode` is `none`, `oscillating`, `steady` or `quasistatic` |
| `relax(most)` | Go to the nearest state at rest. Returns the number of iterations |
| `shearLoop(last)` | Strain and stress in turn, for the last full cycle or the present one |
| `measureShearAgain()` | Forget the moduli, because the tissue has changed |

`status()` has `strain`, `tilt` and `shearRate`. Its `sheared` has the last strain and stress measured, `storage`, `loss`, `change` and the number of the cycle, and `iterations` and `givenUp` for states at rest.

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

1. Derive a class from `Force` ([force.hpp](../engine/src/force.hpp)) and implement `add_forces`, `add_stress` and `energy`. Variables of its own, such as directions, go forward in `advance`. If a force first needs something from every cell, it works that out in `prepare`, as [force_nematic.cpp](../engine/src/force_nematic.cpp) does. [force_propulsion.cpp](../engine/src/force_propulsion.cpp) is a short example.
2. Register its name in `ForceCompute::add` and switch it on in the constructor of `Simulation`.
3. Add the file to `CMakeLists.txt`.
4. If it derives from an energy, add it to `prepare` in `test_mechanics.cpp`. The tests then check its forces and stresses against the energy.
