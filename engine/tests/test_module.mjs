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

// Wet friction.
{
  const engine = make({ boundary: 'open', cells: 150, seed: 2 });
  engine.setTarget(0, 1.0, 3.7);
  engine.setDynamics(0.01, 0, 0);
  assert.equal(engine.run(1), 0);
  assert.match(engine.message(), /friction/);
  assert.notEqual(engine.setWet({ shape: -1 }), '');
  assert.notEqual(engine.setWet({ tolerance: 0 }), '');
  assert.equal(engine.setWet({ enabled: true, contact: 1, shape: 0 }), '');
  assert.equal(engine.run(1), 0);
  assert.match(engine.message(), /shape/);
  assert.equal(engine.setWet({ shape: 1, tolerance: 1e-8, inMyosin: true }), '');
  const before = engine.status().energy;
  assert.equal(engine.run(200), 200);
  assert.ok(engine.status().energy < before);
  const viscous = engine.tensors('viscous', 0).slice();
  assert.equal(viscous.length, 5 * 150);
  assert.ok(viscous.some((x, i) => i % 5 > 1 && x !== 0));
  assert.equal(engine.setWet({ enabled: false }), '');
  engine.update();
  assert.ok(engine.tensors('viscous', 0).every((x, i) => i % 5 < 2 || x === 0));
  engine.delete();
}

// Shear.
{
  const engine = make({ boundary: 'periodic', cells: 60, lattice: 'hexagonal' });
  engine.setTarget(0, 1, 3.5);
  engine.setForce('perimeter', 'k', 0, 0.3);
  engine.setDynamics(0.02, 1, 0);
  engine.setFlips(false, 0.03, 0.045);
  assert.notEqual(engine.setShear({ mode: 'sideways' }), '');
  assert.notEqual(engine.setShear({ mode: 'oscillating', amplitude: 0 }), '');
  assert.equal(engine.setShear({ mode: 'oscillating', amplitude: 0.01, period: 4 }), '');
  assert.equal(engine.run(1000), 1000);                       // five cycles of 200 steps
  let { strain, sheared } = engine.status();
  assert.equal(sheared.cycle, 5);
  assert.ok(sheared.change < 1e-6);
  assert.ok(Math.abs(strain) < 1e-12);
  assert.equal(engine.shearLoop(true).length, 2 * 41);
  assert.ok(sheared.storage > 0 && sheared.loss > 0);
  // A honeycomb is a standard linear solid, see test_shear.cpp.
  const { meanArea } = engine.status(), side = Math.sqrt((2 * meanArea) / (3 * Math.sqrt(3))), pull = 0.6 * (6 * side - 3.5);
  const x = ((2 * Math.PI) / 4) * (side / (6 * pull)), low = (pull * 6 * side) / (4 * meanArea);
  assert.ok(Math.abs(sheared.storage / (low * (1 + (0.5 * x * x) / (1 + x * x))) - 1) < 0.02);
  assert.ok(Math.abs(sheared.loss / ((low * 0.5 * x) / (1 + x * x)) - 1) < 0.03);
  engine.measureShearAgain();
  assert.equal(engine.status().sheared.cycle, 0);

  assert.equal(engine.setShear({ mode: 'steady', rate: 0.5 }), '');
  assert.equal(engine.run(100), 100);
  assert.ok(Math.abs(engine.status().strain - 1) < 1e-9);
  const { tilt, lx, ly } = engine.status();
  assert.ok(Math.abs(tilt - (ly - lx * Math.round(ly / lx))) < 1e-9);

  assert.equal(engine.setShear({ mode: 'quasistatic', step: 0.01 }), '');
  assert.ok(engine.relax(5000) > 0);
  assert.ok(engine.run(2000) > 0);
  ({ strain, sheared } = engine.status());
  assert.ok(sheared.ready && strain > 1.01 && sheared.strain <= strain);
  assert.equal(engine.checkMesh(), '');
  engine.delete();
  const open = make({ boundary: 'open', cells: 60 });
  assert.notEqual(open.setShear({ mode: 'steady', rate: 0.5 }), '');
  open.delete();
}

// The centres of the cells move instead of the vertices.
{
  const engine = make({ boundary: 'periodic', cells: 100, seed: 3 });
  engine.setTarget(0, 1, 3.9);
  engine.setForce('area', 'k', 0, 1);
  engine.setForce('perimeter', 'k', 0, 1);
  engine.setDynamics(0.02, 1, 0);
  assert.equal(engine.seeds().length, 0);
  assert.equal(engine.state().seed.length, 0);
  assert.match(engine.setModel('middle'), /middle/);
  const before = engine.positions().slice();
  assert.equal(engine.setModel('centres'), '');
  assert.equal(engine.seeds().length, 200);
  engine.positions().forEach((x, i) => assert.ok(Math.abs(x - before[i]) < 1e-5));       // nothing has moved since the tissue was made
  assert.equal(engine.setForce('propulsion', 'f', 0, 0.2), '');
  assert.equal(engine.run(2000), 2000);
  assert.ok(engine.status().flips > 0);
  assert.equal(engine.checkMesh(), '');

  // Both ends of a junction are as far from the centre on its left as from that on its right.
  const { junctionVertices, junctionCells } = engine.connectivity(), r = engine.positions(), c = engine.seeds(), { lx, ly } = engine.status();
  const far = (v, k) => {
    const x = r[2 * v] - c[2 * k], y = r[2 * v + 1] - c[2 * k + 1];
    return Math.hypot(x - lx * Math.round(x / lx), y - ly * Math.round(y / ly));
  };
  junctionVertices.forEach((v, i) => {
    const j = i >> 1;
    assert.ok(Math.abs(far(v, junctionCells[2 * j]) - far(v, junctionCells[2 * j + 1])) < 1e-4);
  });
  const state = engine.state();
  state.seed.forEach((x, i) => assert.ok(Math.abs(x - c[i]) < 1e-5));

  const id = engine.connectivity().cellId[5];
  for (const reason of [engine.ablateCells([id]), engine.fuseCells([id, engine.connectivity().cellId[6]]), engine.setShear({ mode: 'steady', rate: 0.1 })]) assert.notEqual(reason, '');
  assert.equal(engine.divideCells([id], true), '');
  assert.equal(engine.status().cells, 101);
  assert.equal(engine.removeCells([id]), '');
  assert.equal(engine.run(2000), 2000);
  assert.equal(engine.status().cells, 100);

  assert.equal(engine.setForce('propulsion', 'f', 0, 0), '');
  const energy = engine.status().energy;
  engine.relax(3000);
  assert.ok(engine.status().energy < energy);
  assert.equal(engine.setModel('vertices'), '');
  assert.equal(engine.seeds().length, 0);
  assert.equal(engine.run(100), 100);
  engine.delete();

  const open = make({ boundary: 'open', cells: 50 });
  assert.match(open.setModel('centres'), /periodic/);
  open.delete();
}

// Large enough to run out of a small stack.
for (const cells of [1500, 5000]) {
  const engine = make({ boundary: 'periodic', cells, seed: 2 });
  engine.setDynamics(0.01, 0, 0);
  assert.equal(engine.setWet({ enabled: true, contact: 1, shape: 1 }), '');
  assert.equal(engine.run(5), 5);
  engine.delete();
}

// The state for other programs.
for (const boundary of ['periodic', 'open']) {
  const engine = make({ boundary, cells: 100, seed: 4 });
  engine.setTarget(0, 1.2, 3.7);
  engine.holdOutline(true);
  const middle = [...engine.connectivity().cellId].find((id) => engine.cellInfo(id).sides === 6);
  assert.equal(engine.ablateCells([middle]), '');
  const s = engine.state(), n = s.fixed.length, periodic = boundary === 'periodic';
  assert.equal(s.r.length, 2 * n);
  assert.equal(s.kind.length, periodic ? 100 : 101);
  assert.equal(s.kind.filter((k) => k === 0).length, 99);
  assert.equal(s.kind.filter((k) => k === 1).length, 1);
  assert.equal(s.start[s.kind.length], s.vertices.length);
  assert.equal(new Set(s.vertices).size, n);
  assert.equal(s.fixed.some(Boolean), !periodic);
  assert.ok(s.kind.every((k, i) => (k ? s.A0[i] === 0 : Math.abs(s.P0[i] - 3.7 * Math.sqrt(1.2)) < 1e-12)));
  engine.delete();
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
  for (const name of ['area', 'perimeter', 'shape', 'pressure', 'shear', 'energy', 'speed', 'direction', 'sides', 'type', 'myosin', 'alignment', 'divergence', 'rotation']) {
    assert.equal(engine.cellValues(name).length, n);
    assert.ok(engine.cellValues(name).every(Number.isFinite));
  }
  const n1 = engine.cellVectors('direction').slice();
  assert.equal(n1.length, 2 * n);
  assert.ok(n1.every((_, i) => i % 2 || Math.abs(Math.hypot(n1[i], n1[i + 1]) - 1) < 1e-6));
  assert.equal(engine.cellVectors('nonsense').length, 0);
  const speed = engine.cellValues('speed').slice(), velocity = engine.cellVectors('velocity');
  assert.ok(speed.every((v, k) => Math.abs(v - Math.hypot(velocity[2 * k], velocity[2 * k + 1])) < 1e-6));
  for (const name of ['length', 'tension', 'myosin']) {
    assert.equal(engine.junctionValues(name).length, c.junctionId.length);
    assert.ok(engine.junctionValues(name).every(Number.isFinite));
  }
  assert.equal(engine.cellValues('nonsense').length, 0);
  engine.delete();
}

// The order of cell shapes: strengths between 0 and 1, exact in a honeycomb, none for wounds.
{
  const honeycomb = make({ boundary: 'periodic', cells: 100, lattice: 'hexagonal' });
  for (const radius of [0, 4]) {
    const order = honeycomb.shapeOrder(radius).slice(), n = honeycomb.connectivity().cellId.length;
    assert.equal(order.length, 10 * n);
    for (let k = 0; k < n; k++)
      for (let p = 2; p <= 6; p++)
        assert.ok(Math.abs(Math.hypot(order[10 * k + 2 * (p - 2)], order[10 * k + 2 * (p - 2) + 1]) - (p === 6 ? 1 : 0)) < 1e-4);
  }
  const decay = honeycomb.orderDecay().slice();
  assert.ok(decay.length > 0 && decay.length % 6 === 0);
  for (let k = 0; k < decay.length; k += 6) assert.ok(decay[k] >= 2 && decay[k + 1] < 1e-4 && Math.abs(decay[k + 5] - 1) < 1e-4);
  honeycomb.delete();

  const engine = make({ boundary: 'open', cells: 200, seed: 3 });
  assert.equal(engine.ablateCells([engine.connectivity().cellId[0]]), '');
  const { cellKind } = engine.connectivity(), order = engine.shapeOrder(0);
  assert.equal(order.length, 10 * cellKind.length);
  assert.ok(order.every((v, i) => (cellKind[Math.floor(i / 10)] === 1 ? Number.isNaN(v) : Math.abs(v) <= 1)));
  engine.delete();
}

// The page's statistics for them.
{
  const { OrderStatistics, distanceCorrelation, meanOrder } = await import('../../docs/js/analysis.js');
  const { BINS, density } = await import('../../docs/js/order.js');
  let seed = 1;
  const random = () => (seed = (seed * 48271) % 2147483647) / 2147483647;
  const x = Array.from({ length: 300 }, random), y = Array.from({ length: 300 }, random);
  const same = distanceCorrelation(x, x, 99, random), apart = distanceCorrelation(x, y, 99, random), bent = distanceCorrelation(x, x.map((v) => (v - 0.5) ** 2), 99, random);
  assert.ok(Math.abs(same.value - 1) < 1e-9 && same.p === 0.01);
  assert.ok(apart.value < 0.15 && apart.p > 0.05);
  assert.ok(bent.value > 0.4 && bent.p === 0.01);                 // no linear correlation, but not independent

  // Two cells and a wound, all with q in the real parts.
  const cells = Float32Array.from([[0.2, 0.4], [0.6, 0.8], [NaN, NaN]].flatMap(([a, b]) => [a, 0, a, 0, a, 0, a, 0, b, 0]));
  assert.ok(Math.abs(meanOrder(cells)[0] - 0.4) < 1e-6 && Math.abs(meanOrder(cells)[4] - 0.6) < 1e-6);
  const statistics = new OrderStatistics();
  statistics.add(cells, 10);
  statistics.add(cells, 10);                                       // the same instant again
  statistics.add(cells, 20);
  const { n, mean, deviation, counts } = statistics.result();
  assert.equal(n, 4);
  assert.ok(Math.abs(mean[0] - 0.4) < 1e-6 && Math.abs(deviation[0] - 0.2) < 1e-6);
  for (let i = 0; i < 5; i++) {
    const { x: at, y: height } = density(counts.subarray(i * BINS, (i + 1) * BINS), deviation[i], 2);
    const area = height.reduce((sum, h, k) => sum + (k ? (h + height[k - 1]) * (at[k] - at[k - 1]) / 2 : 0), 0);
    assert.ok(Math.abs(area - 1) < 0.01);
  }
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

// Every change by hand works through the interface.
{
  const engine = make({ boundary: 'open', cells: 100, seed: 2 });
  engine.setTarget(0, 1.0, 3.7);
  engine.setGrowthRate(0.5);
  const c = engine.connectivity(), centres = engine.centres();
  const order = [...c.cellId].map((id, k) => [Math.hypot(centres[2 * k], centres[2 * k + 1]), id, centres[2 * k], centres[2 * k + 1]]).sort((a, b) => a[0] - b[0]);
  const id = order.map((o) => o[1]);
  const rim = [...c.junctionId].find((_, j) => c.junctionCells[2 * j] === -1 || c.junctionCells[2 * j + 1] === -1);
  assert.equal(engine.addCell(rim), '');
  assert.equal(engine.divideCells([id[0], id[9]], true), '');
  assert.equal(engine.divideCellAlong(id[1], order[1][2], order[1][3], 1, 0, false), '');
  assert.equal(engine.status().cells, 104);
  assert.equal(engine.resizeCells([id[20]], 2), '');
  assert.equal(engine.cellInfo(id[20]).goal, 2);
  assert.equal(engine.removeCells([id[30], id[31]]), '');
  assert.equal(engine.cellInfo(id[30]).leaving, true);
  assert.equal(engine.connectivity().cellLeaving.reduce((x, y) => x + y, 0), 2);
  assert.equal(engine.fuseCells([id[99], id[99]]).length > 0, true);
  assert.equal(engine.run(1000), 1000);
  assert.ok(Math.abs(engine.cellInfo(id[20]).A0 - 2) < 1e-9);
  assert.equal(engine.cellInfo(id[30]), undefined);
  const s = engine.status();
  assert.deepEqual([s.cells, s.cellsDivided, s.cellsAdded, s.cellsRemoved, s.wounds], [102, 3, 1, 2, 0]);
  assert.equal(engine.checkMesh(), '');
  engine.delete();
}

// A crescent of contractile cells in a disc whose outline is held.
{
  const engine = make({ boundary: 'open', cells: 400, seed: 1 });
  engine.setTarget(0, 1, 4);
  assert.equal(engine.setForce('perimeter', 'k', 0, 0.1), '');
  const crescent = engine.crescent(0.75, 0.9, 0.3375).slice();
  assert.ok(crescent.length > 25 && crescent.length < 50);
  for (const [name, type, value] of [['zeta', 1, -1], ['length', 0, 0], ['myosin', 0, 1]]) assert.equal(engine.setForce('nematic', name, type, value), '');
  assert.equal(engine.setMyosin({ tau: 20, shells: 2, feedback: true }), '');
  assert.equal(engine.setMostMyosin(1, 1), '');
  assert.equal(engine.setTypes(crescent, 1), '');
  assert.equal(engine.startMyosin('x'), '');
  assert.equal(engine.connectivity().cellType.reduce((a, b) => a + b, 0), crescent.length);
  engine.holdOutline(true);
  engine.setDynamics(0.05, 1, 0);
  engine.setMemory(4);
  engine.startMeasuring();
  const c = engine.connectivity(), rim = new Set();
  c.junctionId.forEach((_, j) => { if (c.junctionCells[2 * j] < 0 || c.junctionCells[2 * j + 1] < 0) rim.add(c.junctionVertices[2 * j]); });
  const before = engine.positions().slice();
  assert.equal(engine.tensors('rate', 0).length, 0);           // nothing to compare with yet
  assert.equal(engine.run(2000), 2000);
  const after = engine.positions();
  for (const v of rim) assert.ok(before[2 * v] === after[2 * v] && before[2 * v + 1] === after[2 * v + 1]);
  const { total, rearranged, cells } = engine.deformation(true), longer = (t) => (t[2] - t[0]) / 2;
  assert.ok(longer(total) > 0.05);                                 // the active region gets narrower along x and longer along y
  assert.ok(Math.abs(longer(total) - longer(rearranged) - longer(cells)) < 0.3 * longer(total) + 0.03);
  for (const name of ['stress', 'active', 'strain', 'rate', 'rearrangement'])
    for (const size of [0, 3]) {
      const t = engine.tensors(name, size);
      assert.ok(t.length > 0 && t.length % 5 === 0 && t.every(Number.isFinite));
    }
  const grid = engine.flowGrid(1, 1.5);
  assert.equal(grid.v.length, 2 * grid.nx * grid.ny);
  assert.ok(grid.v.some(Number.isNaN) && grid.v.some((v) => v !== 0 && Number.isFinite(v)));
  const id = crescent[0];
  assert.equal(engine.cellInfo(id).type, 1);
  assert.ok(engine.cellInfo(id).myosin > 0.1);
  assert.equal(engine.setTypes([id], 0), '');
  assert.equal(engine.cellInfo(id).myosin, 0);
  assert.notEqual(engine.setTypes([id], -1), '');
  assert.notEqual(engine.setTypes([99999], 1), '');
  assert.notEqual(engine.setMyosin({ tau: -1 }), '');
  assert.notEqual(engine.setMyosin({ power: 3 }), '');
  assert.notEqual(engine.setMostMyosin(1, -1), '');
  assert.notEqual(engine.startMyosin('sideways'), '');
  assert.equal(engine.tensors('nonsense', 1).length, 0);
  engine.holdOutline(false);
  assert.equal(engine.run(100), 100);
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
  for (const change of [() => engine.divideCells([-1], false), () => engine.removeCells([]), () => engine.addCell(0), () => engine.resizeCells([0], -1), () => engine.divideCellAlong(0, NaN, 0, 1, 0, false), () => engine.divideCellAlong(0, 0, 0, 0, 0, false)])
    assert.notEqual(change(), '');
  assert.equal(engine.status().cells, 100);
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
  engine.setForce('propulsion', 'f', 0, c.push);
  engine.setForce('propulsion', 'Dr', 0, c.Dr);
  engine.setDynamics(c.dt, 1, 0);
  if (c.held) {
    engine.holdOutline(true);
    engine.setTypes(engine.crescent(0.75, 0.9, 0.3375).slice(), 1);
    engine.setForce('nematic', 'zeta', 1, c.zeta);
    engine.setForce('nematic', 'length', 0, 0);
    engine.setForce('nematic', 'myosin', 0, 1);
    engine.setMostMyosin(1, c.m0);
    engine.setMyosin({ tau: c.tau, shells: c.shells });
    engine.startMyosin('x');
  }
  assert.equal(engine.run(c.steps), c.steps);
  assert.equal(engine.status().flips, c.t1);
  const r = engine.positions();
  let worst = 0;
  c.r_end.forEach(([x, y], i) => {
    worst = Math.max(worst, Math.abs(x - r[2 * i]), Math.abs(y - r[2 * i + 1]));
  });
  console.log(`${c.box[0] > 0 ? 'periodic' : c.held ? 'streak' : 'open'}, ${c.cells} cells, ${c.steps} steps, ${c.t1} flips: ` +
              `largest difference between native and WebAssembly ${worst.toExponential(1)}`);
  assert.ok(worst < 2e-6);          // positions are handed over in single precision
  engine.delete();
}
console.log('module: all checks passed');
