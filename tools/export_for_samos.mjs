// Writes what the page exports for SAMoS, and how the page itself goes on from there.
//
// usage: node export_for_samos.mjs <folder>
//
// Runs the page's own worker in Node. For each case the folder gets <case>.json and <case>.py, as saved by the page, and
// <case>_expected.json.

import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { samosRemarks, samosScript, samosTissue } from '../docs/js/samos.js';
import { readScene, tissueOptions } from '../docs/js/scene.js';
import { startWorker } from './page_worker.mjs';

const folder = process.argv[2], send = await startWorker();

// before: steps the page makes before the export; steps: how far to compare; exact: false if random numbers or rules differ
const cases = {
  passive: { scene: { tissue: { cells: 150 }, mechanics: { p0: 3.9 } }, before: 100, steps: 1000 },
  stiff: { scene: { tissue: { cells: 100, cellArea: 2.5 }, mechanics: { p0: 3.5, A0: 2.2, kA: 0.7, kP: 0.4 }, dynamics: { friction: 2 } }, before: 0, steps: 1000 },
  'wide-box': { scene: { tissue: { cells: 150, aspect: 1.5 }, mechanics: { p0: 3.7 } }, before: 50, steps: 1000 },
  apart: { scene: { tissue: { cells: 150 }, model: { repulsion: 5, range: 0.7 }, mechanics: { p0: 3.8 } }, before: 50, steps: 1000 },
  crawling: { scene: { tissue: { cells: 150 }, mechanics: { p0: 3.8 }, activity: { v0: 0.2, Dr: 0 }, dynamics: { friction: 1.5 } }, before: 50, steps: 350 },
  noisy: { scene: { tissue: { cells: 100 }, activity: { v0: 0.2, Dr: 0.5, zeta: -0.2 }, dynamics: { noise: 0.002 } }, before: 20, steps: 500, exact: false },
  divided: {
    scene: { tissue: { cells: 100 }, mechanics: { p0: 3.8 } }, before: 20, steps: 200, exact: false,
    change: (ids) => send('edit', { what: 'divide', cells: [ids[20], ids[60]], grow: true }),
  },
};

const list = [];
for (const [name, { scene: given, before, steps, change, exact = true }] of Object.entries(cases)) {
  const scene = readScene({ format: 'vertex-model-scene', version: 1, ...given, model: { moves: 'centres', ...given.model } });
  await send('create', { options: tissueOptions(scene.tissue), scene });
  if (change) await change((await send('table')).id);
  if (before) await send('step', { steps: before });
  const { state, status, changing } = await send('state'), remarks = samosRemarks(scene, state, status, changing);
  writeFileSync(join(folder, `${name}.json`), JSON.stringify(samosTissue(state, status)));
  writeFileSync(join(folder, `${name}.py`), samosScript(scene, state, status, `${name}.json`, remarks));
  await send('step', { steps });
  const end = await send('state'), time = steps * scene.dynamics.dt;
  if (exact && Math.abs(end.status.time - status.time - time) > 1e-9) throw new Error(`${name}: the page has made shorter steps, which SAMoS does not. Compare fewer steps.`);
  writeFileSync(join(folder, `${name}_expected.json`), JSON.stringify(samosTissue(end.state, end.status)));
  list.push({ name, exact, time, flips: end.status.flips - status.flips, box: [status.lx, status.ly], remarks });
}
writeFileSync(join(folder, 'cases.json'), JSON.stringify(list));
