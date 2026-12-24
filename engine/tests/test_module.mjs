// Tests the engine through its JavaScript interface, in Node.
//
// usage: node test_module.mjs <webvm.mjs> [<case.json> ...]
//
// The cases are written by the native export_case with the rule "webvm". The
// module repeats them and must end in the same state.

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const createWebVM = (await import(pathToFileURL(process.argv[2]))).default;
const { Engine } = await createWebVM();

function make(options) {
  const engine = new Engine();
  assert.equal(engine.create(options), '');
  return engine;
}

// The arrays fit together.
for (const boundary of ['periodic', 'open']) {
  const engine = make({ boundary, cells: 200, seed: 3 });
  const c = engine.connectivity();
  const n = c.cellId.length;
  assert.equal(n, 200);
  assert.equal(c.cellStart.length, n + 1);
  assert.equal(c.cellStart[n], c.cellVertices.length);
  assert.equal(c.junctionVertices.length, 2 * c.junctionId.length);
  assert.equal(c.junctionCells.length, 2 * c.junctionId.length);
  assert.equal(engine.centres().length, 2 * n);
  assert.equal([...c.junctionCells].some((k) => k === -1), boundary === 'open');
  assert.ok(Math.max(...c.cellVertices) * 2 + 1 < engine.positions().length);
  const mean = [...engine.cellValues('area')].reduce((a, b) => a + b, 0) / n;
  assert.ok(Math.abs(mean - 1) < 1e-5);
  for (const name of ['area', 'perimeter', 'shape', 'pressure', 'shear', 'energy', 'sides']) {
    assert.equal(engine.cellValues(name).length, n);
    assert.ok(engine.cellValues(name).every(Number.isFinite));
  }
  for (const name of ['length', 'tension']) {
    assert.equal(engine.junctionValues(name).length, c.junctionId.length);
    assert.ok(engine.junctionValues(name).every(Number.isFinite));
  }
  assert.equal(engine.cellValues('nonsense').length, 0);
  engine.delete();
}

// A cut changes the connectivity, and the wound closes.
{
  const engine = make({ boundary: 'open', cells: 150, seed: 1 });
  engine.setTarget(0, 1.0, 3.7);
  engine.setForce('margin', 'wound', 0, 0.5);
  const centres = engine.centres();
  let middle = 0;
  for (let i = 1; i < centres.length / 2; i++)
    if (Math.hypot(centres[2 * i], centres[2 * i + 1]) < Math.hypot(centres[2 * middle], centres[2 * middle + 1])) middle = i;
  const before = engine.connectivityVersion();
  assert.equal(engine.ablateCells([engine.connectivity().cellId[middle]]), '');
  assert.notEqual(engine.connectivityVersion(), before);
  assert.equal([...engine.connectivity().cellKind].filter((k) => k === 1).length, 1);
  for (let k = 0; k < 1500 && engine.status().wounds > 0; k++) assert.equal(engine.run(20), 20);
  assert.equal(engine.status().wounds, 0);
  assert.equal(engine.status().woundsClosed, 1);
  assert.equal(engine.checkMesh(), '');
  engine.delete();
}

// Refusals come back as text, not as exceptions.
{
  const engine = new Engine();
  assert.equal(engine.run(10), 0);
  assert.notEqual(engine.ablateJunction(1), '');
  assert.notEqual(engine.create({ cells: 2 }), '');
  assert.notEqual(engine.create({ boundary: 'sideways' }), '');
  assert.equal(engine.create({ cells: 100 }), '');
  assert.notEqual(engine.setTarget(0, -1, 3.7), '');
  assert.notEqual(engine.setForce('area', 'nonsense', 0, 1), '');
  assert.notEqual(engine.ablateJunction(100000), '');
  engine.setDynamics(10, 1, 0);
  assert.equal(engine.run(10), 0);
  assert.match(engine.message(), /time step/);
  engine.delete();
}

// The same run as in the native engine.
for (const path of process.argv.slice(3)) {
  const c = JSON.parse(readFileSync(path));
  const engine = make({ boundary: c.box[0] > 0 ? 'periodic' : 'open', cells: c.cells, seed: c.seed, relax: 2 });
  engine.setTarget(0, c.A0, c.p0);
  engine.setFlips(true, 0.03, 0.045);
  engine.setForce('area', 'k', 0, c.k_area);
  engine.setForce('perimeter', 'k', 0, c.k_perimeter);
  engine.setDynamics(c.dt, 1, 0);
  assert.equal(engine.run(c.steps), c.steps);
  assert.equal(engine.status().flips, c.t1);
  const r = engine.positions();
  let worst = 0;
  c.r_end.forEach(([x, y], i) => {
    worst = Math.max(worst, Math.abs(x - r[2 * i]), Math.abs(y - r[2 * i + 1]));
  });
  console.log(`${c.box[0] > 0 ? 'periodic' : 'open'}, ${c.cells} cells, ${c.steps} steps, ${c.t1} flips: ` +
              `largest difference between native and WebAssembly ${worst.toExponential(1)}`);
  assert.ok(worst < 2e-6);          // positions are handed over in single precision
  engine.delete();
}
console.log('module: all checks passed');
