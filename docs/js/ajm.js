// Go on with AJM, the research code this page's engine comes from.
//
// ajmTissue() writes the tissue in AJM's JSON format, and ajmScript() a Python
// script that reads it and makes the same model. AJM's energy has factors 1/2:
//
//    E = sum_c [ kappa/2 (A - A0)^2 + Gamma/2 (P - P0)^2 ],   kappa = 2 k_A,  Gamma = 2 k_P.
//
// tools/test_ajm_export.py runs exported files in AJM and compares the result.

import { shearMode, stepsPerCycle, usesMyosin } from './scene.js';

const PASSIVE = 'passive', ACTIVE = 'active', OUTSIDE = 2;

/** The tissue. state is what the engine's state() returns, status what status() returns. */
export function ajmTissue(state, status) {
  const { r, fixed, kind, type, start, vertices, A0, P0, direction, myosin } = state;
  const neighbours = Array.from(fixed, () => new Set()), edge = new Uint8Array(fixed.length), faces = [];
  for (let f = 0; f < kind.length; f++) {
    const ids = Array.from(vertices.slice(start[f], start[f + 1])), outer = kind[f] !== 0;
    ids.forEach((v, k) => {
      const w = ids[(k + 1) % ids.length];
      neighbours[v].add(w);
      neighbours[w].add(v);
      if (outer) edge[v] = 1;
    });
    faces.push({
      id: f, original_id: f, outer, nsides: ids.length, type: !outer && type[f] ? ACTIVE : PASSIVE, vertices: ids,
      A0: A0[f], P0: P0[f], n: [direction[2 * f], direction[2 * f + 1]], myo: Array.from(myosin.slice(start[f], start[f + 1])),
    });
  }
  const mesh = {
    vertices: Array.from(fixed, (held, i) => ({
      id: i, r: [r[2 * i], r[2 * i + 1]], type: 'regular', constraint: held ? 'fixed' : 'none', boundary: !!edge[i], erased: false,
      coordination: neighbours[i].size, neighbours: [...neighbours[i]].sort((a, b) => a - b),
    })),
    faces,
  };
  if (status.periodic) mesh.box = { periodic: true, ...(status.tilt ? { a: [status.lx, 0], b: [status.tilt, status.ly] } : { lx: status.lx, ly: status.ly }) };
  return { mesh, system: { time: status.time } };
}

/** The way the script shears the box: 'steady', 'oscillating' or 'none'. */
const shearing = (scene) => (scene.wet.enabled || shearMode(scene) === 'quasistatic' ? 'none' : shearMode(scene));

/** What AJM does differently from this page, or cannot do at all, for this tissue. */
export function ajmRemarks(scene, state, status, { leaving = 0, growing = 0 } = {}) {
  const { mechanics, flips } = scene, remarks = [];
  const wounds = status.wounds > 0, outline = state.kind.includes(OUTSIDE), held = state.fixed.some(Boolean);
  if (wounds) remarks.push('Wounds become holes. AJM does not close them.');
  if (wounds && outline && !held && mechanics.woundTension !== mechanics.outlineTension)
    remarks.push('AJM has one line tension for all edges. The script uses that of the wounds, also for the outline.');
  if (outline && !held && flips.enabled) remarks.push('AJM also flips junctions that touch the outline. This page does not.');
  remarks.push('This page keeps vertices from crossing the sides of cells and wounds, and junctions that cannot flip from shrinking to nothing. AJM does not, so the two runs slowly drift apart.');
  if (leaving) remarks.push('Cells that are being removed stay in the tissue, with the preferred area they have now.');
  else if (growing) remarks.push('Cells that are growing or shrinking keep the preferred area they have now.');
  if (shearMode(scene) === 'quasistatic')
    remarks.push('The script does not shear the tissue. It lets it relax in the box as it is now, and time passes.');
  else if (shearMode(scene) !== shearing(scene))
    remarks.push('The script does not shear the tissue, because AJM cannot shear a tilted box with wet friction. The box stays as it is now.');
  if (scene.activity.v0 > 0)
    remarks.push('A cell with more sides pushes harder in AJM. Here all cells push equally hard. The two agree for cells with six neighbours.');
  if (scene.activity.v0 > 0 || (!scene.wet.enabled && scene.dynamics.noise > 0)) remarks.push('The random numbers are different.');
  return remarks;
}

const python = (value) => (typeof value === 'boolean' ? (value ? 'True' : 'False') : typeof value === 'number' ? String(+value.toPrecision(15)) : JSON.stringify(value));

/** The Python script. input is the name of the file with the tissue. */
export function ajmScript(scene, state, status, input, remarks = []) {
  const { mechanics, activity, myosin, dynamics, wet, shear, flips } = scene, sheared = shearing(scene);
  const held = state.fixed.some(Boolean), myosinUsed = usesMyosin(scene) && activity.zeta !== 0, active = activity.zeta !== 0;
  const edgeTension = status.wounds > 0 ? mechanics.woundTension : state.kind.includes(OUTSIDE) ? mechanics.outlineTension : 0;
  const push = activity.v0 * (wet.enabled ? 1 : dynamics.friction), feedback = myosinUsed && myosin.feedback;
  const full = myosinUsed && wet.enabled && wet.inMyosin;
  const afloat = push > 0 && wet.enabled && wet.surface === 0 && !held;

  const values = [
    ['KAPPA', 2 * mechanics.kA, 'area stiffness, twice the k_A of the page'],
    ['GAMMA', 2 * mechanics.kP, 'perimeter stiffness, twice the k_P of the page'],
    edgeTension !== 0 && ['EDGE_TENSION', edgeTension, 'line tension of free edges'],
    active && ['ZETA', activity.zeta, 'active stress of the active cells; they contract if it is negative'],
    push > 0 && ['PUSH', push, 'self-propulsion'],
    push > 0 && ['TURNING', activity.Dr, 'rotational diffusion of the directions'],
    ...(wet.enabled ? [
      ['SURFACE', wet.surface, 'friction with the surface'],
      ['CONTACT', wet.contact, 'friction between neighbours'],
      ['SIDE', wet.side, 'friction along junctions'],
      ['SHAPE', wet.shape, 'friction inside a cell'],
    ] : [
      ['FRICTION', dynamics.friction, 'friction with the surface'],
      ['NOISE', dynamics.noise, 'temperature of the noise'],
    ]),
    feedback && ['TAU', myosin.tau, 'response time of the myosin'],
    feedback && ['SHELLS', Math.round(myosin.shells), 'neighbour shells over which the stress is averaged'],
    flips.enabled && ['SHORTEST', flips.minLength * status.cellSize, 'junctions shorter than this flip'],
    flips.enabled && ['AFTER_FLIP', Math.max(flips.newLength, 1.001 * flips.minLength) * status.cellSize, 'length of a junction after the flip'],
    sheared === 'steady' && ['RATE', shear.rate, 'strain of the box per time'],
    ...(sheared === 'oscillating' ? [
      ['AMPLITUDE', shear.amplitude, 'largest strain of the box'],
      ['CYCLE', stepsPerCycle(shear.period, dynamics.dt), 'steps in one cycle'],
      ['PHASE', status.sheared.phase, 'part of the cycle that has passed at the start'],
    ] : []),
    ['DT', sheared === 'oscillating' ? shear.period / stepsPerCycle(shear.period, dynamics.dt) : dynamics.dt, 'time step'],
  ].filter(Boolean);
  const wide = Math.max(...values.map(([name, value]) => name.length + python(value).length)) + 3;
  const constants = values.map(([name, value, meaning]) => `${name} = ${python(value)}`.padEnd(wide) + `  # ${meaning}`);

  const lines = (...all) => all.flat(Infinity).filter((line) => typeof line === 'string');
  const forces = lines(
    'force = Force(system)',
    `for name in ${active ? '("area", "perimeter", "lin")' : '("area", "perimeter")'}:`,
    '    force.add(name)',
    '    force.set_flag(name, "use_cell_type")',
    'force.set_flag("perimeter", "use_P0")          # A0 and P0 of every cell come from the file',
    myosinUsed && `force.set_flag("lin", ${activity.axis === 'myosin' ? '"use_myosin_only"' : '"use_myosin_shape"'})`,
    'for name in types:',
    '    force.set_params("area", name, {"kappa": KAPPA})',
    '    force.set_params("perimeter", name, {"gamma": GAMMA, "lambda": 0.0})',
    active && `    force.set_params("lin", name, {"zeta": ZETA if name == "${ACTIVE}" else 0.0})`,
    edgeTension !== 0 && [
      'force.add("boundary_tension")',
      'force.set_flag("boundary_tension", "use_cell_type")',
      'for name in types:',
      '    force.set_params("boundary_tension", name, {"lambda": -EDGE_TENSION})        # a positive lambda pushes the ends of a junction apart',
    ],
    push > 0 && [
      'force.add("self-propulsion")',
      'force.set_flag("self-propulsion", "use_cell_type")',
      'for name in types:',
      '    force.set_params("self-propulsion", name, {"v0": PUSH})',
    ],
  );
  const integrators = lines(
    'integrate = Integrate(system, force, args.seed)',
    wet.enabled ? [
      'integrate.add("rel_velocity_wet")',
      'integrate.set_params("rel_velocity_wet", {',
      '    "gamma": SURFACE, "zeta_cell": CONTACT, "zeta_vertex": SIDE, "eta_shape": SHAPE, "T": 0.0,',
      '    "solver_tolerance": 1e-10, "solver_max_iter": 1500,',
      '})',
      'integrate.set_string_params("rel_velocity_wet", {',
      `    "solver": "direct", "frame": "auto", "force_balance": ${afloat ? '"frame_reaction"' : '"error"'}, "stress_model": "rayleigh",`,
      '})',
    ] : [
      'integrate.add("brownian")',
      'integrate.set_params("brownian", {"gamma": FRICTION, "T": NOISE})',
    ],
    push > 0 && [
      'integrate.add("rot")',
      'integrate.set_params("rot", {"Dr": TURNING})',
    ],
    myosinUsed && [
      !feedback && '# The myosin stays as it is, with an endless response time. New junctions need the stress that q_myosin works out.',
      'integrate.add("q_myosin")',
      `integrate.set_params("q_myosin", {"m0": 1.0, "tau_m": ${feedback ? 'TAU' : '1e300'}, "n_cells": ${feedback ? 'SHELLS' : '0'}})`,
      `integrate.set_string_params("q_myosin", {"cell_type": "${ACTIVE}"})`,
      `for flag in ("average_stress", "delay_myo"${full ? ', "full_stress"' : ''}):`,
      '    integrate.set_flag("q_myosin", flag)',
    ],
    'integrate.set_dt(DT)',
  );
  const topology = lines(
    'topology = Topology(system, force, args.seed)',
    flips.enabled && [
      'topology.set_flag("random_rosette_split")      # needed for T1=True below',
      `topology.set_params({"min_edge_len": SHORTEST, "new_edge_len": AFTER_FLIP${myosinUsed ? ', "myosin": 1.0' : ''}})`,
    ],
    flips.enabled && myosinUsed && [
      '# New junctions get the myosin that fits the stress of their cell.',
      full && 'check_full_stress(topology)',
      'topology.set_flag("stress_based_myo")',
      `topology.set_string_params({"myosin_for_cell_type": "${ACTIVE}", "myosin_stress": "${full ? 'full' : 'mechanical'}"})`,
    ],
  );
  const run = flips.enabled ? 'T1=True' : 'topological_change=False';
  const strain = sheared === 'steady' ? 'RATE*DT' : 'strain(done + 1) - strain(done)';
  const indent = (all) => all.map((line) => (line ? `    ${line}` : line));

  return `${[
    '#!/usr/bin/env python3',
    `"""Go on with a tissue from the web page of the vertex model in AJM.`,
    '',
    `The tissue is that of the page at time ${+status.time.toPrecision(12)}, with the settings it had when this file was saved.`,
    'All numbers are in the units of AJM, whose energy is',
    '',
    '    E = sum over cells of KAPPA/2 (A - A0)^2 + GAMMA/2 (P - P0)^2.',
    '',
    ...(remarks.length ? ['Differences from the page:', ...remarks.map((remark) => `- ${remark}`), ''] : []),
    'Python has to find ajm.so, for example with',
    '',
    '    PYTHONPATH=<folder of AJM>/build python3 <this file>',
    '',
    'The output goes to a folder: cells and junctions as VTP files for ParaView, and the',
    'tissue as JSON files, which AJM and AJMAnalysis can read.',
    '"""',
    '',
    'import argparse',
    sheared === 'oscillating' ? 'from math import pi, sin\nfrom pathlib import Path' : 'from pathlib import Path',
    '',
    'from ajm import Dump, Force, Integrate, Simulation, System, Tissue, Topology',
    '',
    ...constants,
    ...(full && flips.enabled ? ['', '',
      'def check_full_stress(topology):',
      '    """Older versions of AJM ignore this option without a word."""',
      '    try:',
      '        topology.set_string_params({"myosin_stress": "does this option exist?"})',
      '    except RuntimeError:',
      '        return',
      '    raise SystemExit("This script needs a newer AJM, one whose topology knows the option myosin_stress.")'] : []),
    ...(sheared === 'oscillating' ? ['', '',
      'def strain(step):',
      '    """Strain of the box after so many steps, counted from the middle of the cycle."""',
      '    return AMPLITUDE*sin(2*pi*(PHASE + step/CYCLE))'] : []),
    ...(sheared !== 'none' ? ['', '',
      'def shear(tissue, strain):',
      '    """Shear the box and all vertices.',
      '',
      '    A box whose upper side has moved by its whole width is the same box again, and the least tilt is',
      '    taken. AJM folds forces into the box like positions, and in a strongly tilted box they come out wrong.',
      '    """',
      '    tissue.transform(1.0, strain, 0.0, 1.0)',
      '    width, tilt, _, height = tissue.get_vertex(0).r.box()',
      '    widths = round(tilt/width)',
      '    if widths != 0:',
      '        places = [(vertex, vertex.r.x, vertex.r.y) for vertex in tissue.vertices()]',
      '        tissue.transform(1.0, -widths*width/height, 0.0, 1.0)',
      '        for vertex, x, y in places:',
      '            vertex.r.x, vertex.r.y = x, y'] : []),
    '', '',
    'def main():',
    ...indent([
      'parser = argparse.ArgumentParser(description="Go on with a tissue from the web page of the vertex model.")',
      `parser.add_argument("--input", type=Path, default=Path(__file__).with_name(${python(input)}), help="the tissue")`,
      'parser.add_argument("--time", type=float, default=100.0, help="how long to run")',
      'parser.add_argument("--every", type=float, default=5.0, help="time between two outputs")',
      'parser.add_argument("--output", type=Path, default=Path("output"), help="folder for the results")',
      'parser.add_argument("--seed", type=int, default=1, help="for random numbers")',
      'args = parser.parse_args()',
      'steps, chunk = round(args.time/DT), max(1, round(args.every/DT))',
      '',
      'tissue = Tissue()',
      'system = System(tissue)',
      'system.read_input(str(args.input), read_params=True)          # read_params: with the myosin of every side',
      'types = sorted({cell.property().type_name for cell in tissue.cells()})',
      '',
      ...forces,
      '',
      ...integrators,
      '',
      ...topology,
      '',
      'simulation = Simulation(system, integrate, force, topology)',
      'simulation.print_freq = 0',
      'dump = Dump(system, force)',
      'args.output.mkdir(parents=True, exist_ok=True)',
      '',
      'def write(step):',
      '    name = f"{step:08d}"',
      '    dump.dump_cells(str(args.output/f"cells_{name}.vtp"))',
      '    dump.dump_junctions(str(args.output/f"junctions_{name}.vtp"))',
      '    dump.dump_json(str(args.output/f"tissue_{name}.json"))',
      '    print(f"time {step*DT:g} of {steps*DT:g}", flush=True)',
      '',
      'write(0)',
      'done = 0',
      'while done < steps:',
      '    n = min(chunk, steps - done)',
      ...(sheared === 'none' ? [`    simulation.run(n, ${run})`, '    done += n'] : [
        '    for _ in range(n):',
        `        shear(tissue, ${strain})`,
        `        simulation.run(1, ${run})`,
        '        done += 1',
      ]),
      '    write(done)',
    ]),
    '', '',
    'if __name__ == "__main__":',
    '    main()',
  ].join('\n')}\n`;
}
