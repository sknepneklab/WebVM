# How WebVM differs from AJM

WebVM's engine started from AJM's core. The half-edge mesh, the direct T1, the area and perimeter forces, the cell stress and the Brownian integrator follow AJM. AJM itself has not been changed.

## Agreement

`tools/compare_with_ajm.py` gives both codes the same tissue, with κ = 2 k_A, Γ = 2 k_P and Λ = Γ P0, because AJM's energy has factors ½. With WebVM's constraints switched off:

| Quantity | Largest difference |
|---|---|
| Forces, areas, perimeters | below 1e-13 |
| Positions after 1000 steps with about 60 flips (periodic) | 1.2e-12 |
| Positions in open tissues, 40 and 60 steps without flips | 4e-13 |
| Positions of self-propelled cells in a honeycomb, 200 steps, directions fixed | 3e-14 |

Not compared with AJM: runs of open tissues with flips, because the rules at the outline differ, and wounds. The forces around wounds are checked against the energy instead. Cell stresses are checked against the energy too.

## Problems fixed

"Tested" means the problem was reproduced in AJM. The others come from reading its code.

| In AJM | In WebVM |
|---|---|
| Every vector is folded back into the periodic box, forces included. A force larger than half the box length comes out wrong (tested: 546 became 22). Typical forces are far smaller | Only positions and distances between points know about the box |
| A junction with one end on the outline can flip, and vertices then carry a wrong boundary flag (tested) | No flips at the outline. Whether something is on the outline is read off the connectivity, never stored |
| A cell whose signed area becomes negative is marked as outside and loses its forces | A face is a cell, a wound or the outside, and only a change of connectivity can alter that |
| A flip does not check whether the two cells that meet already share a junction | Such flips are refused |
| Removing a junction does not update boundary flags and does not check whether both sides belong to the same cell | Ablation merges a whole patch in one go and refuses anything that would tear the mesh |
| Boundary tension acts on any junction whose two ends are flagged as boundary, including inner ones | It acts only on junctions with a wound or the outside on one side |
| Large faces: areas are wrong for faces wider than half the box, and the code stops at 50 sides | No limit on size or number of sides |
| The mesh check misses changes of V − E + F | It is checked |
| Flips back and forth are all counted as T1s | They are counted separately |

## Not in AJM

- Wounds as faces of their own, which can lose sides by flips and close.
- The two [constraints](engine.md#constraints) that keep boundaries from crossing themselves. Without them, between 2 and 7 of 12 random open tissues had a crossed outline within a short run, depending on the parameters. They change a run slightly even in ordinary conditions: in one comparison half of the vertices stayed within 3e-4 of the run without them, while the largest difference was 0.1 cell sizes.
- Building tissues inside the engine.
- The limit on how far forces may move a vertex in one step. A run stops with a message instead of blowing up.
- Cells that grow or shrink over time, new cells at the outline, and [driven junctions](engine.md#growth-and-driven-junctions).

## The same idea, done differently

- **Division.** The daughters get A0 and P0 as in AJM with its option `use_p0`: A0 in proportion to their areas and P0 = p0√A0. The code is new. It keeps the new junctions long enough that they do not flip at once, and it can also divide along a given line and at the outline.
- **Removal.** AJM's ingression turns a cell into a point in one step. Here the cell first shrinks and loses its sides, so that nothing jumps.

- **Self-propulsion.** In AJM a vertex feels the average of v0 n over the cells around it, whatever their number of sides. Here a cell exerts the force f n in total, shared equally by its vertices. The two agree if every cell has six vertices and f = 2 v0, which is how they were compared. In a disordered tissue they differ: in AJM a cell with more sides pushes harder.
- **Turning of the directions.** Here the angle has the variance 2 Dr t, as in ActiveLoops and in AJM's integrator `rot`. AJM's Brownian integrator uses Dr t, so its Dr corresponds to half that value here.

## Left out on purpose

- T1s that go through a fourfold vertex.
- Everything else AJM can do that the first version does not need, such as wet friction, spokes, viscoelastic terms, turnover and checkpoints.

## A rule that was tried and dropped

Flips back and forth can be avoided by flipping a junction only if the forces then make the new one grow. In soft, noisy tissue this slowed down the cells far too much. At p0 = 4.0 and T = 0.005 the mean square displacement after t = 300 was:

| Flip length | AJM's rule | Only if it grows |
|---|---|---|
| 0.03 | 0.46 | 0.12 |
| 0.015 | 0.39 | 0.16 |
| 0.0075 | 0.35 | 0.24 |

Both appear to approach a common value for short flip lengths, and AJM's rule is much closer to it at 0.03. WebVM therefore uses AJM's rule.
