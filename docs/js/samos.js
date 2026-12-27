// Go on with SAMoS, the code of the active vertex model. Only for tissues in
// which the centres of the cells move.
//
// samosTissue() writes the cell centres in SAMoS's JSON format, and
// samosScript() a Python script that reads them and makes the same model.
// SAMoS's energy has factors 1/2, and the preferred perimeter is in its last term:
//
//    E = sum_c [ K/2 (A - A0)^2 + Gamma/2 P^2 + Lambda P ],   K = 2 k_A,  Gamma = 2 k_P,  Lambda = -Gamma P0.
//
// tools/test_samos_export.py runs exported files in SAMoS and compares the result.

/** The cells. state is what the engine's state() returns, status what status() returns. */
export function samosTissue(state, status) {
  const { kind, type, seed, direction, A0 } = state, { lx, ly, cellSize } = status, fold = (v, l) => v - l * Math.round(v / l);
  return {
    format: 'samos', schema_version: 1,
    metadata: { description: 'Cell centres from the web page of the vertex model', time: status.time },
    box: { lengths: [lx, ly, 10 * cellSize], periodic: true },
    particles: Array.from(kind, (_, f) => ({
      id: f, type: type[f] + 1, r: [fold(seed[2 * f], lx), fold(seed[2 * f + 1], ly), 0], n: [direction[2 * f], direction[2 * f + 1], 0], normal: [0, 0, 1],
      A0: A0[f], boundary: false,
    })),
  };
}

/** What SAMoS does differently from this page, or cannot do at all, for this tissue. */
export function samosRemarks(scene, state, status, { leaving = 0, growing = 0 } = {}) {
  const remarks = [], { activity, dynamics } = scene, usual = state.P0[0];
  if (activity.zeta !== 0) remarks.push('The active stress is left out. SAMoS does not have it.');
  if (state.P0.some((P0) => Math.abs(P0 - usual) > 1e-9 * Math.max(1, usual)))
    remarks.push('All cells get the preferred perimeter of a normal cell. Here cells that have divided, grown or shrunk have one of their own.');
  if (leaving) remarks.push('Cells that are being removed stay in the tissue, with the preferred area they have now.');
  else if (growing) remarks.push('Cells that are growing or shrinking keep the preferred area they have now.');
  remarks.push('This page makes shorter time steps while two centres are very close. SAMoS does not. If cells jump, choose a smaller DT.');
  if (activity.v0 > 0 || dynamics.noise > 0) remarks.push('The random numbers are different.');
  return remarks;
}

const python = (value) => (typeof value === 'number' ? String(+value.toPrecision(15)) : JSON.stringify(value));

/** The Python script. input is the name of the file with the cells. */
export function samosScript(scene, state, status, input, remarks = []) {
  const { mechanics: { A0, p0, kA, kP }, activity: { v0, Dr }, dynamics: { dt, friction, noise }, model: { repulsion, range } } = scene, size = status.cellSize;
  const push = v0 > 0, apart = repulsion > 0;
  const values = [
    ['K', 2 * kA, 'area stiffness, twice the k_A of the page'],
    ['GAMMA', 2 * kP, 'perimeter stiffness, twice the k_P of the page'],
    ['LAMBDA', -2 * kP * p0 * Math.sqrt(A0), '-GAMMA*P0, where P0 is the preferred perimeter'],
    apart && ['REPULSION', repulsion, 'stiffness of the repulsion between centres'],
    apart && ['RANGE', range * size, 'range of this repulsion'],
    push && ['PUSH', friction * v0, 'self-propulsion'],
    push && ['TURNING', Dr, 'rotational diffusion of the directions'],
    ['FRICTION', friction, 'friction with the surface'],
    noise > 0 && ['NOISE', noise, 'temperature of the noise'],
    ['NEAR', 1.4 * size, 'distance within which SAMoS looks for neighbours'],
    ['DT', dt, 'time step'],
  ].filter(Boolean);
  const wide = Math.max(...values.map(([name, value]) => name.length + python(value).length)) + 3;
  const lines = [
    '#!/usr/bin/env python3',
    '"""Go on with a tissue from the web page of the vertex model in SAMoS.',
    '',
    `The tissue is that of the page at time ${+status.time.toPrecision(12)}, with the settings it had when this file was saved.`,
    'The centres of the cells move, and the cells are their Voronoi polygons. The energy is',
    '',
    '    E = sum over cells of K/2 (A - A0)^2 + GAMMA/2 P^2 + LAMBDA P.',
    '',
    ...(remarks.length ? ['Differences from the page:', ...remarks.map((remark) => `- ${remark}`), ''] : []),
    'Python has to find the package samos, for example with',
    '',
    '    PYTHONPATH=<folder of SAMoS>/python python3 <this file>',
    '',
    'The output goes to a folder: cells and centres as VTP files for ParaView, and the',
    'centres as JSON files, which SAMoS can read.',
    '"""',
    '',
    'import argparse',
    'from pathlib import Path',
    '',
    'import samos',
    '',
    ...values.map(([name, value, meaning]) => `${name} = ${python(value)}`.padEnd(wide) + `  # ${meaning}`),
    '',
    '',
    'def main():',
    '    parser = argparse.ArgumentParser(description="Go on with a tissue from the web page of the vertex model.")',
    `    parser.add_argument("--input", type=Path, default=Path(__file__).with_name(${python(input)}), help="the cells")`,
    '    parser.add_argument("--time", type=float, default=100.0, help="how long to run")',
    '    parser.add_argument("--every", type=float, default=5.0, help="time between two outputs")',
    '    parser.add_argument("--output", type=Path, default=Path("output"), help="folder for the results")',
    '    parser.add_argument("--seed", type=int, default=1, help="for random numbers")',
    '    args = parser.parse_args()',
    '    steps, chunk = round(args.time/DT), max(1, round(args.every/DT))',
    '    args.output.mkdir(parents=True, exist_ok=True)',
    '',
    '    system = samos.System(str(args.input), messenger=samos.Messenger(str(args.output/"messages.txt")))',
    '    near = samos.NeighbourList(system, rcut=NEAR, pad=0.2*NEAR, triangulation=True)',
    '    plane = samos.Constrainer(system)',
    '    plane.add("plane")',
    '',
    '    potential = samos.Potential(system)',
    '    potential.add_pair("vp", near, K=K, gamma=GAMMA, params={"lambda": LAMBDA}, compute_stress=True)',
    apart && '    potential.add_pair("soft", near, k=REPULSION, a=RANGE)',
    push && '    potential.add_external("self_propulsion", alpha=PUSH)',
    '',
    '    integrators = samos.IntegratorManager(system, plane, potential=potential, nlist=near)',
    '    integrators.set_dt(DT)',
    `    integrators.add("brownian_pos", seed=args.seed, mu=1/FRICTION${noise > 0 ? ', temperature=NOISE' : ''})`,
    push && Dr > 0 && '    integrators.add("brownian_align", seed=args.seed + 1, nu=2*TURNING)        # nu is twice the diffusion constant',
    '',
    '    simulation = samos.Simulation(system, integrators, plane, potential=potential, nlist=near)',
    '    dumps = [',
    '        samos.Dump(system, "cells", near, type="vtp", freq=1, dual=True, directory=str(args.output)),',
    '        samos.Dump(system, "centres", near, type="vtp", freq=1, include_mesh=True, directory=str(args.output)),',
    '        samos.Dump(system, "tissue", near, type="json", freq=1, directory=str(args.output)),',
    '    ]',
    '',
    '    def write(step):',
    '        for dump in dumps:',
    '            dump.dump(step)',
    '        print(f"time {step*DT:g} of {steps*DT:g}", flush=True)',
    '',
    '    write(0)',
    '    done = 0',
    '    while done < steps:',
    '        n = min(chunk, steps - done)',
    '        simulation.run(n - 1, verbose=False)          # run(k) makes k + 1 steps',
    '        done += n',
    '        write(done)',
    '',
    '',
    'if __name__ == "__main__":',
    '    main()',
  ];
  return `${lines.filter((line) => typeof line === 'string').join('\n')}\n`;
}
