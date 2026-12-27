// Owns the engine. The page sends commands and gets frames back.
//
// After each frame the worker waits until the page has drawn it, so the two
// can never drift apart and frames do not pile up.

import createWebVM from '../engine/webvm.mjs';
import { OrderStatistics, Tracker, cellMean, distanceCorrelation, elongation, meanOrder } from './analysis.js';
import { Box } from './box.js';
import { PS, direction, strength } from './order.js';
import { movesCentres, shearMode, tissueOptions, usesMyosin } from './scene.js';

const FLOW_WIDTH = 1.5;            // cell sizes over which the flow is averaged
const MOST_PAIRED = 1000;          // cells in a test for independence. Its time grows with the square of their number
const LONGEST_FRAME = 40;          // ms spent stepping before a frame is sent, whatever stepsPerFrame says

let engine = null;
let running = false;
let waiting = false;               // a frame is on its way to the page
let scheduled = false;
let stepsPerFrame = 10;
let shown = { cells: 'plain', junctions: 'plain', arrows: 'none', flow: 'none', tensors: 'none', square: 3, memory: 5, order: false, p: 2, radius: 0, cell: -1, junction: -1 };
let applied = {};                  // settings that are not simply sent again with every change, because that would undo changes made by hand
let sentVersion = -1;
let tissueNumber = 0;
let msPerStep = 0.1;
let settings = null;
const tracker = new Tracker();
const orders = new OrderStatistics();

const refuse = (reason) => { if (reason) throw new Error(reason); };

function mark() {
  const { cellId, cellKind } = engine.connectivity();
  tracker.mark(cellId, cellKind, engine.centres(), new Box(engine.status()), engine.status().time);
  orders.clear();
}

/** Let every cell push itself so hard that a tissue in which all push the same way moves with speed v0. */
function push(v0) {
  // The push of a cell has to move two vertices, since a sheet with three junctions at each vertex has two per cell.
  // If the centres of the cells move, it has to move only one point.
  // With wet friction there is no such simple relation, and the force is that for a friction of 1.
  const points = movesCentres(settings) ? 1 : 2;
  refuse(engine.setForce('propulsion', 'f', 0, points * (settings.wet.enabled ? 1 : settings.dynamics.friction) * v0));
}

/** Do something if one of these settings has changed since it was last done. */
function whenChanged(name, values, action) {
  const key = JSON.stringify(values);
  if (applied[name] === key) return;
  action();
  applied[name] = key;
}

function applyModel() {
  const { moves, repulsion, range } = settings.model;
  whenChanged('model', moves, () => {
    if (moves === 'centres') refuse(engine.setShear({ mode: 'none' }));
    refuse(engine.setModel(moves));
  });
  refuse(engine.setForce('repulsion', 'k', 0, repulsion));
  refuse(engine.setForce('repulsion', 'range', 0, range * engine.status().cellSize));
}

function applyActivity() {
  const { activity, myosin } = settings, used = usesMyosin(settings);
  refuse(engine.setForce('nematic', 'zeta', 0, 0));
  refuse(engine.setForce('nematic', 'zeta', 1, activity.zeta));
  refuse(engine.setForce('nematic', 'length', 0, activity.axis === 'myosin' ? 0 : 1));
  refuse(engine.setForce('nematic', 'myosin', 0, used ? 1 : 0));
  refuse(engine.setMyosin({ feedback: myosin.feedback, tau: myosin.tau, shells: Math.round(myosin.shells) }));
  refuse(engine.setMostMyosin(1, used ? 1 : 0));
  const { which, outer, inner, separation } = activity;
  whenChanged('region', [which, outer, inner, separation], () => {
    const { cellId, cellKind } = engine.connectivity(), all = [...cellId].filter((_, k) => cellKind[k] === 0);
    refuse(engine.setTypes(all, which === 'all' ? 1 : 0));
    if (which === 'crescent') refuse(engine.setTypes(engine.crescent(outer, inner, separation).slice(), 1));
  });
  whenChanged('myosin', [used, myosin.start], () => refuse(engine.startMyosin(myosin.start)));
}

function applyFriction() {
  const { dynamics, wet: { enabled, contact, side, shape, surface, inMyosin } } = settings;
  refuse(engine.setWet({ enabled, contact, side, shape, inMyosin }));
  engine.setDynamics(dynamics.dt, enabled ? surface : dynamics.friction, enabled ? 0 : dynamics.noise);
}

function applyShear() {
  refuse(engine.setShear({ ...settings.shear, mode: shearMode(settings) }));
  const { mechanics, activity, dynamics: { friction, noise }, wet } = settings;
  whenChanged('response', [mechanics, activity, friction, noise, wet], () => engine.measureShearAgain());
}

function applySettings() {
  const { mechanics, dynamics, flips } = settings;
  applyModel();
  whenChanged('outline', mechanics.holdOutline, () => engine.holdOutline(mechanics.holdOutline));
  refuse(engine.setTarget(0, mechanics.A0, mechanics.p0));
  refuse(engine.setForce('area', 'k', 0, mechanics.kA));
  refuse(engine.setForce('perimeter', 'k', 0, mechanics.kP));
  refuse(engine.setForce('margin', 'wound', 0, mechanics.woundTension));
  refuse(engine.setForce('margin', 'outline', 0, mechanics.outlineTension));
  refuse(engine.setFlips(flips.enabled, flips.minLength, flips.newLength));
  push(settings.activity.v0);
  refuse(engine.setForce('propulsion', 'Dr', 0, settings.activity.Dr));
  applyActivity();
  engine.setGrowthRate(settings.growth.rate);
  applyFriction();
  applyShear();
  stepsPerFrame = dynamics.stepsPerFrame;
}

/** Let the tissue come to rest without noise, with passive cells and with friction only with the surface. Gives up quietly after a while: a floppy tissue relaxes slowly. */
function settle(longest = 400) {
  const { dt, friction } = settings.dynamics;
  refuse(engine.setShear({ mode: 'none' }));
  refuse(engine.setWet({ enabled: false }));
  engine.setDynamics(dt, friction, 0);
  push(0);
  refuse(engine.setForce('nematic', 'zeta', 1, 0));
  refuse(engine.setMyosin({ feedback: false }));
  if (shearMode(settings) !== 'none') {
    engine.relax(20000);                            // the answer to a small strain is only right if nothing else moves
  } else {
    const chunk = Math.max(1, Math.round(5 / dt));
    let before = engine.status().energy;
    for (let t = 0; t < longest; t += 5) {
      if (engine.run(chunk) < chunk) break;
      const now = engine.status().energy;
      if (Math.abs(before - now) < 1e-7 * engine.status().cells) break;
      before = now;
    }
  }
  applyFriction();
  applyShear();
  push(settings.activity.v0);
  applyActivity();
}

function woundArea() {
  const areas = engine.cellValues('area'), { cellKind } = engine.connectivity();
  return areas.reduce((sum, area, k) => sum + (cellKind[k] === 1 ? area : 0), 0);
}

function sendFrame(extra = {}) {
  if (!engine) return;
  const c = engine.connectivity();
  const status = engine.status();
  const frame = { type: 'frame', tissue: tissueNumber, running, status, driven: engine.drivenJunction(), ...extra };
  const transfer = [];
  const take = (view) => {
    const copy = view.slice();
    transfer.push(copy.buffer);
    return copy;
  };
  const version = engine.connectivityVersion();
  if (version !== sentVersion) {
    frame.connectivity = Object.fromEntries(Object.entries(c).map(([name, view]) => [name, take(view)]));
    sentVersion = version;
  }
  frame.positions = take(engine.positions());
  frame.centres = take(engine.centres());
  frame.moves = settings.model.moves;
  if (movesCentres(settings)) frame.seeds = take(engine.seeds());
  const order = engine.shapeOrder(0).slice();
  frame.meanOrder = meanOrder(order);
  if (shown.order) {
    orders.add(order, status.steps);
    orders.addDecay(() => engine.orderDecay().slice(), status.steps);
    frame.orders = orders.result();
    frame.order = order;                               // of each cell, for graphs
    frame.directors = shown.radius > 0 ? engine.shapeOrder(shown.radius).slice() : order;          // for the picture
  }
  if (shown.cells !== 'plain') {
    frame.cells = shown.cells;
    frame.cellValues = shown.cells === 'order' ? Float32Array.from({ length: order.length / 10 }, (_, k) => strength(frame.directors, k, shown.p)) : take(engine.cellValues(shown.cells));
    frame.p = shown.p;
  }
  if (shown.junctions !== 'plain') frame.junctionValues = take(engine.junctionValues(shown.junctions));
  if (shown.arrows === 'velocity' || (shown.arrows === 'direction' && settings.activity.v0 > 0)) {
    frame.arrows = shown.arrows;
    frame.cellVectors = take(engine.cellVectors(shown.arrows));
  }
  if (shown.flow !== 'none') {
    const grid = engine.flowGrid(status.cellSize, FLOW_WIDTH * status.cellSize);
    frame.flow = { ...grid, v: take(grid.v) };
  }
  if (shown.tensors !== 'none') {
    frame.tensors = take(engine.tensors(shown.tensors, shown.square > 1 ? shown.square * status.cellSize : 0));
    frame.tensorKind = shown.tensors;
  }
  frame.elongation = elongation(engine.deformation(true));
  frame.meanShape = cellMean(engine.cellValues('shape'), engine.connectivity().cellKind);
  frame.msd = tracker.update(engine.connectivity().cellId, engine.connectivity().cellKind, engine.centres(), new Box(status));
  if (shearMode(settings) === 'oscillating') frame.loop = { last: engine.shearLoop(true).slice(), now: engine.shearLoop(false).slice() };
  frame.markedAt = tracker.start;
  frame.woundArea = status.wounds ? woundArea() : 0;
  frame.cell = engine.cellInfo(shown.cell);
  frame.junction = engine.junctionInfo(shown.junction);
  waiting = true;
  postMessage(frame, transfer);
}

function tick() {
  scheduled = false;
  if (!running || waiting || !engine) return;
  const n = Math.max(1, Math.min(stepsPerFrame, Math.floor(LONGEST_FRAME / msPerStep)));
  const start = performance.now();
  const done = engine.run(n);
  if (done > 0) msPerStep = 0.8 * msPerStep + 0.2 * (performance.now() - start) / done;
  if (done < n) {
    running = false;
    sendFrame({ stopped: engine.message() });
  } else {
    sendFrame();
  }
}

function schedule() {
  if (scheduled || !running || waiting) return;
  scheduled = true;
  setTimeout(tick, 0);
}

const commands = {
  /** Without constraints only to compare with AJM, which has none. */
  create({ options, scene, constraints = true }) {
    const fresh = new engine.constructor();
    const reason = fresh.create(options);
    if (reason) {
      fresh.delete();
      throw new Error(reason);            // the tissue on screen stays
    }
    engine.delete();
    engine = fresh;
    settings = scene;
    sentVersion = -1;
    tissueNumber++;
    running = false;
    applied = {};
    engine.setConstraints(constraints);
    engine.setMemory(shown.memory);
    applySettings();
    if (scene.tissue.settle) {
      settle();
      refuse(engine.startMyosin(scene.myosin.start));       // again, for the junctions as they are now
      engine.startMeasuring();
    }
    engine.update();
    mark();
  },
  settings(scene) {
    const before = settings;
    settings = scene;
    try {
      applySettings();
    } catch (error) {
      settings = before;
      applySettings();
      throw error;
    }
    engine.update();
  },
  show(what) {
    if (what.order && !shown.order) orders.clear();
    shown = { ...shown, ...what };
    engine.setMemory(shown.memory);
  },
  run() { running = true; },
  pause() { running = false; },
  step({ steps }) {
    running = false;
    if (engine.run(steps) < steps) throw new Error(engine.message());
  },
  mark,
  settle({ longest }) { settle(longest); },
  drive({ junction, speed }) { refuse(engine.driveJunction(junction, speed)); },
  release() { engine.releaseJunction(); },

  /** A change made by hand. Returns a remark if only a part of it could be done. */
  edit({ what, cells = [], junction, lines = [], grow = false, factor = 1 }) {
    const changes = {
      cut: () => (junction === undefined ? engine.ablateCells(cells) : engine.ablateJunction(junction)),
      remove: () => engine.removeCells(cells),
      fuse: () => (junction === undefined ? engine.fuseCells(cells) : engine.fuseAcross(junction)),
      divide: () => engine.divideCells(cells, grow),
      // Several cells along one line. It counts as done if any of them divides.
      divideAlong: () => {
        const refused = lines.map(({ cell, x, y, dx, dy }) => engine.divideCellAlong(cell, x, y, dx, dy, grow)).filter(Boolean);
        return refused.length === lines.length ? refused[0] ?? 'Nothing is selected.' : '';
      },
      resize: () => engine.resizeCells(cells, factor),
      add: () => engine.addCell(junction),
      activate: () => engine.setTypes(cells, 1),
      calm: () => engine.setTypes(cells, 0),
    };
    const reason = changes[what]();
    if (!['activate', 'calm'].includes(what)) tracker.forget([...cells, ...lines.map((line) => line.cell)]);
    refuse(reason);
    return engine.message();
  },

  /** Everything about all cells, for a file. */
  table() {
    const { cellId, cellKind } = engine.connectivity(), centres = engine.centres();
    const table = {
      id: [...cellId], wound: [...cellKind], x: [...cellId].map((_, k) => centres[2 * k]), y: [...cellId].map((_, k) => centres[2 * k + 1]),
    };
    const names = ['area', 'perimeter', 'shape', 'sides', 'pressure', 'shear', 'energy', 'speed', 'divergence', 'rotation', 'type'];
    if (settings.activity.v0 > 0) names.push('direction');
    if (settings.activity.zeta !== 0) names.push('alignment');
    if (usesMyosin(settings)) names.push('myosin');
    for (const name of names) table[name] = [...engine.cellValues(name)];
    const order = engine.shapeOrder(0).slice();
    for (const p of PS) table[`q${p}`] = table.id.map((_, k) => strength(order, k, p));
    for (const p of PS) table[`angle${p}`] = table.id.map((_, k) => (180 / Math.PI) * direction(order, k, p));
    return table;
  },

  /** Do two kinds of order of the same cell have anything to do with each other? */
  independence({ first, second }) {
    const order = engine.shapeOrder(0).slice(), cells = [];
    for (let k = 0; k < order.length / 10; k++) if (!Number.isNaN(order[10 * k])) cells.push(k);
    while (cells.length > MOST_PAIRED) cells.splice(Math.floor(Math.random() * cells.length), 1);
    const [x, y] = [first, second].map((p) => cells.map((k) => strength(order, k, p)));
    return { ...distanceCorrelation(x, y), cells: cells.length };
  },

  /** Bring another tissue with the present mechanics to rest, and return its energy per cell. The tissue on screen stays as it is. */
  rest({ moves, p0, cells, seed, most }) {
    const { mechanics, flips, tissue } = settings, other = new engine.constructor();
    try {
      refuse(other.create({ boundary: 'periodic', cells, cellArea: tissueOptions(tissue).cellArea, relax: Math.round(tissue.relax), seed }));
      refuse(other.setModel(moves));
      refuse(other.setTarget(0, mechanics.A0, p0));
      refuse(other.setForce('area', 'k', 0, mechanics.kA));
      refuse(other.setForce('perimeter', 'k', 0, mechanics.kP));
      refuse(other.setFlips(true, flips.minLength, flips.newLength));
      other.relax(most);
      return other.status().energy / cells;
    } finally {
      other.delete();
    }
  },

  /** Everything another program needs to go on from here. */
  state() {
    const copy = Object.fromEntries(Object.entries(engine.state()).map(([name, view]) => [name, view.slice()]));
    const { cellId, cellKind, cellLeaving } = engine.connectivity();
    const cells = [...cellId].filter((_, k) => cellKind[k] === 0).map((id) => engine.cellInfo(id));
    return {
      state: copy, status: engine.status(),
      changing: { leaving: cellLeaving.reduce((sum, x) => sum + x, 0), growing: cells.filter((c) => Math.abs(c.size - c.goal) > 1e-9).length },
    };
  },

  /** All tensors on the squares that are set for the picture, one row per square and kind. */
  tensors({ square }) {
    const size = square > 1 ? square * engine.status().cellSize : 0;
    return ['stress', 'active', ...(settings.wet.enabled ? ['viscous'] : []), 'strain', 'rate', 'rearrangement'].flatMap((kind) => {
      const t = engine.tensors(kind, size), rows = [];
      for (let i = 0; i < t.length; i += 5) rows.push([kind, ...t.slice(i, i + 5)]);
      return rows;
    });
  },
};

onmessage = ({ data }) => {
  if (data.type === 'drawn') {
    waiting = false;
    schedule();
    return;
  }
  const reply = { type: 'reply', id: data.id };
  try {
    reply.value = commands[data.type](data.payload ?? {});
  } catch (error) {
    reply.error = error.message || String(error);
  }
  if (settings) sendFrame();            // first, so the page has seen the result when the command is done
  postMessage(reply);
  schedule();
};

const { Engine } = await createWebVM();
engine = new Engine();
postMessage({ type: 'ready' });
