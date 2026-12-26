// Writes what the page exports for AJM, and how the page itself goes on from there.
//
// usage: node export_for_ajm.mjs <folder> [<most steps to compare>]
//
// Runs the page's own worker in Node, without the constraints that AJM does not have. For each case the folder gets
// <case>.json and <case>.py, as saved by the page, and <case>_expected.json.

import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import example from '../docs/examples/streak.js';
import { ajmRemarks, ajmScript, ajmTissue } from '../docs/js/ajm.js';
import { readScene, tissueOptions } from '../docs/js/scene.js';

const folder = process.argv[2], most = Number(process.argv[3] ?? Infinity), pending = new Map();
let next = 1, ready;
const started = new Promise((resolve) => { ready = resolve; });
globalThis.onmessage = null;
globalThis.postMessage = (message) => {
  if (message.type === 'ready') ready();
  if (message.type !== 'reply') return;
  const { resolve, reject } = pending.get(message.id);
  if (message.error) reject(new Error(message.error));
  else resolve(message.value);
};
await import('../docs/js/worker.js');
await started;
const send = (type, payload) => new Promise((resolve, reject) => {
  pending.set(next, { resolve, reject });
  globalThis.onmessage({ data: { id: next++, type, payload } });
});

const disc = { boundary: 'open', cells: 300, seed: 4 };
const streak = {
  tissue: disc, mechanics: { p0: 3.9, kP: 0.1, holdOutline: true },
  activity: { zeta: -1, axis: 'myosin', which: 'crescent' }, myosin: { tau: 5 }, dynamics: { dt: 0.02 },
};
const wet = { enabled: true, contact: 1, side: 0.2, shape: 1.5 };

// before: steps the page makes before the export; later: settings that change at the export; steps: how far to compare; exact: false if random numbers or rules differ
const cases = {
  passive: { scene: { tissue: { cells: 150 }, mechanics: { p0: 3.9 } }, before: 100, steps: 1500 },
  streak: { scene: streak, before: 200, steps: 1500 },
  'streak-frozen-myosin': { scene: { ...streak, myosin: { feedback: false } }, before: 200, steps: 500 },
  // Later a flip makes a junction next to it short enough to flip as well. AJM visits junctions in the order of the
  // file and does both in one step, the page does them in two.
  'streak-shape': { scene: { ...streak, activity: { ...streak.activity, axis: 'shape', zeta: 0.5 } }, before: 200, steps: 400 },
  'wet-streak': { scene: { ...streak, wet }, before: 200, steps: 1000 },
  'wet-streak-both': { scene: { ...streak, activity: { ...streak.activity, axis: 'both' }, wet: { ...wet, inMyosin: false, surface: 0.3 } }, before: 200, steps: 500 },
  'wet-passive': { scene: { tissue: { cells: 150 }, mechanics: { p0: 3.9 }, wet }, before: 50, steps: 500 },
  shear: { scene: { tissue: { cells: 150 }, mechanics: { p0: 3.6 }, shear: { mode: 'steady', rate: 0.3 }, dynamics: { dt: 0.01 } }, before: 300, steps: 2000 },
  'shear-to-and-fro': { scene: { tissue: { cells: 150 }, mechanics: { p0: 3.6 }, shear: { mode: 'oscillating', amplitude: 0.4, period: 5 }, dynamics: { dt: 0.01 } }, before: 157, steps: 1000 },
  // The box is tilted and stays so.
  'wet-tilted': {
    scene: { tissue: { cells: 150 }, mechanics: { p0: 3.7 }, wet, shear: { mode: 'steady', rate: 0.3 } }, before: 100, later: { shear: { mode: 'none' } }, steps: 300,
  },
  'wet-shear': { scene: { tissue: { cells: 100 }, wet, shear: { mode: 'steady', rate: 0.3 } }, before: 20, steps: 50, exact: false },
  'at-rest': { scene: { tissue: { cells: 100 }, shear: { mode: 'quasistatic', step: 0.01 } }, before: 2000, steps: 50, exact: false },
  crawling: { scene: { tissue: { cells: 100, lattice: 'hexagonal' }, activity: { v0: 0.2, Dr: 0 }, flips: { enabled: false } }, before: 0, steps: 200 },
  'wet-crawling': { scene: { tissue: { cells: 100, lattice: 'hexagonal' }, activity: { v0: 0.2, Dr: 0 }, flips: { enabled: false }, wet }, before: 0, steps: 200 },
  free: { scene: { tissue: { ...disc, cells: 150 }, mechanics: { outlineTension: 0.4 }, flips: { enabled: false } }, before: 10, steps: 20 },
  wound: {
    scene: { tissue: { cells: 150, cellArea: 1.3 }, mechanics: { woundTension: 0.5, A0: 1.3 }, growth: { rate: 10 } }, before: 20, steps: 40,
    change: async (ids) => {
      await send('edit', { what: 'cut', cells: [ids[20]] });
      await send('edit', { what: 'divide', cells: [ids[60]], grow: false });
      await send('edit', { what: 'resize', cells: [ids[90]], factor: 1.3 });
    },
  },
  'streak-of-the-page': { scene: { ...example.scene, dynamics: { dt: 0.1 }, wet: { ...example.scene.wet, enabled: true } }, before: 50, steps: 100 },
  noisy: { scene: { tissue: { cells: 100 }, activity: { v0: 0.2, Dr: 0.5 }, dynamics: { noise: 0.002 } }, before: 20, steps: 200, exact: false },
};

const list = [], only = process.env.ONLY?.split(',');
for (const [name, { scene: given, before, later, steps: wanted, change, exact = true }] of Object.entries(cases)) {
  if (only && !only.includes(name)) continue;
  const steps = Math.min(wanted, most);
  let scene = readScene({ format: 'vertex-model-scene', version: 1, ...given });
  await send('create', { options: tissueOptions(scene.tissue), scene, constraints: false });
  if (change) await change((await send('table')).id);
  if (before) await send('step', { steps: before });
  if (later) {
    scene = readScene({ format: 'vertex-model-scene', version: 1, ...given, ...later });
    await send('settings', scene);
  }
  const { state, status, changing } = await send('state'), remarks = ajmRemarks(scene, state, status, changing);
  writeFileSync(join(folder, `${name}.json`), JSON.stringify(ajmTissue(state, status)));
  writeFileSync(join(folder, `${name}.py`), ajmScript(scene, state, status, `${name}.json`, remarks));
  await send('step', { steps });
  const end = await send('state');
  writeFileSync(join(folder, `${name}_expected.json`), JSON.stringify(ajmTissue(end.state, end.status)));
  list.push({ name, exact, time: exact ? end.status.time - status.time : steps * scene.dynamics.dt, flips: end.status.flips - status.flips, box: status.periodic ? [status.lx, status.ly, end.status.tilt] : null, remarks });
}
writeFileSync(join(folder, 'cases.json'), JSON.stringify(list));
