// Compares the order of cell shapes with the active vertex model of Happel, Oberschelp et al.,
// eLife 14, RP105680 (2025): the mean q2 and q6 in its Figure 8, and Q2 and Q6 for circles of
// 8 cell radii in Figure 9. The settings are those of Table 1 in its Appendix 1.
//
//   node tools/compare_order.mjs [number of tissues for each point]
//
// The energy of the paper has a factor of one half, so both stiffnesses are 0.5 here.

import { availableParallelism } from 'node:os';
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import createWebVM from '../docs/engine/webvm.mjs';

const P0 = [3.5, 3.625, 3.75, 3.875], V0 = [0.1, 0.2, 0.3, 0.4], TIME = 300, DT = 0.01;

// Read off the colours of the figures, rows by v0 and columns by p0.
const PAPER = {
  q2: [[0.130, 0.166, 0.219, 0.272], [0.192, 0.229, 0.267, 0.307], [0.239, 0.264, 0.295, 0.335], [0.263, 0.292, 0.319, 0.360]],
  q6: [[0.830, 0.793, 0.680, 0.499], [0.767, 0.674, 0.567, 0.492], [0.636, 0.554, 0.516, 0.481], [0.582, 0.547, 0.496, 0.470]],
};

/** Means over all cells and times of one run. */
async function measure({ p0, v0, seed }) {
  const { Engine } = await createWebVM(), engine = new Engine();
  engine.create({ boundary: 'periodic', cells: 100, cellArea: 1, relax: 100, seed });
  engine.setTarget(0, 1, p0);
  engine.setForce('area', 'k', 0, 0.5);
  engine.setForce('perimeter', 'k', 0, 0.5);
  engine.setForce('propulsion', 'f', 0, 2 * v0);
  engine.setForce('propulsion', 'Dr', 0, 0.05);
  engine.setDynamics(DT, 1, 0);
  const sum = { q2: 0, q6: 0, Q2: 0, Q6: 0 };
  let n = 0;
  for (let t = 1; t <= TIME; t++, n++) {
    const steps = Math.round(1 / DT);
    if (engine.run(steps) < steps) throw new Error(engine.message());
    const order = engine.shapeOrder(0);
    for (let k = 0; k < order.length; k += 10) {
      sum.q2 += Math.hypot(order[k], order[k + 1]) / (order.length / 10);
      sum.q6 += Math.hypot(order[k + 8], order[k + 9]) / (order.length / 10);
    }
    const decay = engine.orderDecay();
    for (let k = 0; k < decay.length; k += 6)
      if (decay[k] === 8) {
        sum.Q2 += decay[k + 1];
        sum.Q6 += decay[k + 5];
      }
  }
  const flips = engine.status().lastingFlips;
  engine.delete();
  return { ...Object.fromEntries(Object.entries(sum).map(([name, x]) => [name, x / n])), flips };
}

if (!isMainThread) {
  parentPort.on('message', async (job) => parentPort.postMessage({ job, result: await measure(job) }));
} else {
  const tissues = Number(process.argv[2] ?? 4), jobs = [], results = new Map();
  for (const v0 of V0) for (const p0 of P0) for (let seed = 1; seed <= tissues; seed++) jobs.push({ p0, v0, seed });
  const total = jobs.length;
  await new Promise((done, fail) => {
    for (let i = 0; i < Math.min(total, Math.max(1, availableParallelism() - 2)); i++) {
      const worker = new Worker(new URL(import.meta.url), { workerData });
      worker.on('error', fail);
      worker.on('message', ({ job, result }) => {
        const key = `${job.v0} ${job.p0}`;
        results.set(key, [...(results.get(key) ?? []), result]);
        if (jobs.length) worker.postMessage(jobs.shift());
        else worker.terminate();
        if ([...results.values()].flat().length === total) done();
      });
      worker.postMessage(jobs.shift());
    }
  });
  const worst = {};
  for (const name of ['q2', 'q6', 'Q2', 'Q6']) {
    console.log(`\n${name}${PAPER[name] ? ', here (paper)' : ''}    columns: p0 = ${P0.join(', ')}`);
    V0.forEach((v0, j) => console.log(`v0 = ${v0}  ${P0.map((p0, i) => {
      const values = results.get(`${v0} ${p0}`).map((r) => r[name]), mean = values.reduce((a, b) => a + b, 0) / values.length;
      const spread = Math.sqrt(values.reduce((a, b) => a + (b - mean) ** 2, 0) / Math.max(1, values.length - 1));
      const paper = PAPER[name]?.[j][i];
      if (paper) worst[name] = Math.max(worst[name] ?? 0, Math.abs(mean - paper));
      return `${mean.toFixed(3)} ± ${spread.toFixed(3)}${paper ? ` (${paper.toFixed(3)})` : ''}`;
    }).join('   ')}`));
  }
  console.log(`\nlargest difference of the means: ${Object.entries(worst).map(([name, x]) => `${name} ${x.toFixed(3)}`).join(', ')}`);
  console.log(`T1s per run: ${V0.map((v0) => P0.map((p0) => Math.round(results.get(`${v0} ${p0}`).reduce((a, r) => a + r.flips, 0) / tissues)).join(' ')).join(' | ')}`);
}
