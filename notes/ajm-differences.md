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
| Positions with active stress and a held outline, 1000 steps, up to 181 flips, with and without feedback | 3e-14 |
| Myosin in the same runs | 8e-14 |
| Positions with wet friction that differs between cell types: periodic, open, and active with a held outline, up to 102 flips | 1.4e-12 |
| Viscous stress of the cells in the same runs, relative | 2e-12 |
| Positions in a box sheared at a constant rate, 1000 steps up to a strain of 3, 341 flips | 1.9e-12 |
| Positions and viscous stress (relative) after one step of shear with wet friction | 5e-15 |
| Strain, rates of deformation, rotation and rearrangement, compared with AJMAnalysis | 2e-14 |

Not compared with AJM: runs of open tissues with flips, because the rules at the outline differ, and wounds. The forces around wounds are checked against the energy instead. Cell stresses are checked against the energy too.

`tools/test_ajm_export.py` checks the export of the page. It uses the page's own code to set up 18 tissues, exports them in the middle of a run and lets AJM go on with the exported script. Again without WebVM's constraints, 15 of them agreed to 7e-12 or better in all positions, after 20 to 2000 steps with up to 520 flips. Among them are holes, divided and resized cells, a free edge with tension, self-propulsion on a honeycomb, dry and wet friction, steady and oscillating shear, a tilted box, and the streak of 2000 cells. The other three are only run: one has noise, and two are sheared on the page but not by the script.

- AJM visits junctions in the order of the exported file. If a flip makes a junction next to it short enough to flip too, AJM can flip it in the same step and WebVM in the next one. From then on the runs differ in details.
- With its constraints, the page itself soon differs from AJM near very short junctions and at free edges.

## Problems fixed

"Tested" means the problem was reproduced in AJM. The others come from reading its code.

| In AJM | In WebVM |
|---|---|
| Every vector is folded back into the periodic box, forces included. A force larger than half the box length comes out wrong (tested: 546 became 22). Typical forces are far smaller, but in a strongly sheared box they are large enough. At a strain of 2.28 AJM moved two vertices by 4 times the shortest junction length in one step (tested). The exported script avoids this by keeping the tilt below half the width of the box | Only positions and distances between points know about the box |
| A junction with one end on the outline can flip, and vertices then carried a wrong boundary flag (tested). AJM corrects the flags since 24 December 2026 (commit 4310c16) | No flips at the outline. Whether something is on the outline is read off the connectivity, never stored |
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
- [Shear](engine.md#shear) in small steps with the tissue at rest in between, moduli measured during a run, and wet friction in a box that is already tilted while it is sheared.
- The limit on how far forces may move a vertex in one step. A run stops with a message instead of blowing up.
- Cells that grow or shrink over time, new cells at the outline, and [driven junctions](engine.md#growth-and-driven-junctions).

## The same idea, done differently

- **Division.** The daughters get A0 and P0 as in AJM with its option `use_p0`: A0 in proportion to their areas and P0 = p0√A0. The code is new. It keeps the new junctions long enough that they do not flip at once, and it can also divide along a given line and at the outline.
- **Removal.** AJM's ingression turns a cell into a point in one step. Here the cell first shrinks and loses its sides, so that nothing jumps.

- **Self-propulsion.** In AJM a vertex feels the average of v0 n over the cells around it, whatever their number of sides. Here a cell exerts the force f n in total, shared equally by its vertices. The two agree if every cell has six vertices and f = 2 v0, which is how they were compared. In a disordered tissue they differ: in AJM a cell with more sides pushes harder.
- **Cells without myosin.** In AJM's `force_myo_lin` a cell without any myosin has Q = −½ I, which acts like a pressure. Here Q = 0. The two agree as long as only cells with ζ = 0 lack myosin.
- **Tension from active stress.** AJM adds the part of the active force along a junction to its tension. Here the junction tension comes from the perimeters alone, and the active stress is shown as a stress of the cells.
- **Neighbour shells for the myosin feedback.** AJM also counts shells through the outside, so that two cells at opposite ends of an open tissue can be second neighbours. Here shells go through cells only. The comparison uses active cells far from the outline, where it makes no difference.
- **Centres of cells.** Links between cells join the centroids, as in AJM's C++ code. AJMAnalysis uses the mean of the vertices. The comparison gives it the centroids, and nothing in AJMAnalysis is changed.
- **Turning of the directions.** Here the angle has the variance 2 Dr t, as in ActiveLoops and in AJM's integrator `rot`, which the exported script uses. AJM's Brownian integrator uses Dr t, so its Dr corresponds to half that value here.
- **Sign of the boundary tension.** Here a positive line tension makes an edge shorter. In AJM's `boundary_tension` a positive `lambda` makes it longer.
- **Wet friction.** The equations are those of `rel_velocity_wet`, the solver is not. Without a surface or fixed vertices a net force has no effect, as with AJM's `frame_reaction`; AJM's default is to refuse it. The viscous stress has only its symmetric part. AJM's older virial formula (`legacy_virial`, its default) is left out.

## Left out on purpose

- T1s that go through a fourfold vertex.
- The other rules AJM has for myosin. Only the one is here in which myosin follows the averaged stress (`average_stress` with `delay_myo`), not the one that depends on the tension of a junction (`k_tension`).
- Everything else AJM can do that the first version does not need, such as spokes, viscoelastic terms, turnover and checkpoints.

## A rule that was tried and dropped

Flips back and forth can be avoided by flipping a junction only if the forces then make the new one grow. In soft, noisy tissue this slowed down the cells far too much. At p0 = 4.0 and T = 0.005 the mean square displacement after t = 300 was:

| Flip length | AJM's rule | Only if it grows |
|---|---|---|
| 0.03 | 0.46 | 0.12 |
| 0.015 | 0.39 | 0.16 |
| 0.0075 | 0.35 | 0.24 |

Both appear to approach a common value for short flip lengths, and AJM's rule is much closer to it at 0.03. WebVM therefore uses AJM's rule.
