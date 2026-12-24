// Owns the engine. The page sends commands and gets frames back.
//
// After each frame the worker waits until the page has drawn it, so the two
// can never drift apart and frames do not pile up.

import createWebVM from '../engine/webvm.mjs';
import { Tracker, cellMean } from './analysis.js';

const LONGEST_FRAME = 40;          // ms spent stepping before a frame is sent, whatever stepsPerFrame says

let engine = null;
let running = false;
let waiting = false;               // a frame is on its way to the page
let scheduled = false;
let stepsPerFrame = 10;
let shown = { cells: 'plain', junctions: 'plain', arrows: 'none', cell: -1, junction: -1 };
let sentVersion = -1;
let tissueNumber = 0;
let msPerStep = 0.1;
let settings = null;
const tracker = new Tracker();

const refuse = (reason) => { if (reason) throw new Error(reason); };

function box() {
  const s = engine.status();
  return s.periodic ? [s.lx, s.ly] : [0, 0];
}

function mark() {
  const { cellId, cellKind } = engine.connectivity();
  tracker.mark(cellId, cellKind, engine.centres(), box(), engine.status().time);
}

/** Let every cell push itself so hard that a tissue in which all push the same way moves with speed v0. */
function push(v0) {
  // The push of a cell has to move two vertices, since a sheet with three junctions at each vertex has two per cell.
  refuse(engine.setForce('propulsion', 'f', 0, 2 * settings.dynamics.friction * v0));
}

function applySettings() {
  const { mechanics, dynamics, flips } = settings;
  refuse(engine.setTarget(0, mechanics.A0, mechanics.p0));
  refuse(engine.setForce('area', 'k', 0, mechanics.kA));
  refuse(engine.setForce('perimeter', 'k', 0, mechanics.kP));
  refuse(engine.setForce('margin', 'wound', 0, mechanics.woundTension));
  refuse(engine.setForce('margin', 'outline', 0, mechanics.outlineTension));
  refuse(engine.setFlips(flips.enabled, flips.minLength, flips.newLength));
  push(settings.activity.v0);
  refuse(engine.setForce('propulsion', 'Dr', 0, settings.activity.Dr));
  engine.setGrowthRate(settings.growth.rate);
  engine.setDynamics(dynamics.dt, dynamics.friction, dynamics.noise);
  stepsPerFrame = dynamics.stepsPerFrame;
}

/** Let the tissue come to rest without noise and with cells that do not push. Gives up quietly after a while: a floppy tissue relaxes slowly. */
function settle(longest = 400) {
  const { dt, friction, noise } = settings.dynamics;
  engine.setDynamics(dt, friction, 0);
  push(0);
  const chunk = Math.max(1, Math.round(5 / dt));
  let before = engine.status().energy;
  for (let t = 0; t < longest; t += 5) {
    if (engine.run(chunk) < chunk) break;
    const now = engine.status().energy;
    if (Math.abs(before - now) < 1e-7 * engine.status().cells) break;
    before = now;
  }
  engine.setDynamics(dt, friction, noise);
  push(settings.activity.v0);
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
  if (shown.cells !== 'plain') frame.cellValues = take(engine.cellValues(shown.cells));
  if (shown.junctions !== 'plain') frame.junctionValues = take(engine.junctionValues(shown.junctions));
  if (shown.arrows === 'velocity' || (shown.arrows === 'direction' && settings.activity.v0 > 0)) {
    frame.arrows = shown.arrows;
    frame.cellVectors = take(engine.cellVectors(shown.arrows));
  }
  frame.meanShape = cellMean(engine.cellValues('shape'), engine.connectivity().cellKind);
  frame.msd = tracker.update(engine.connectivity().cellId, engine.connectivity().cellKind, engine.centres());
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
  create({ options, scene }) {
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
    applySettings();
    if (scene.tissue.settle) settle();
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
  show(what) { shown = { ...shown, ...what }; },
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
    };
    const reason = changes[what]();
    tracker.forget([...cells, ...lines.map((line) => line.cell)]);
    refuse(reason);
    return engine.message();
  },

  /** Everything about all cells, for a file. */
  table() {
    const { cellId, cellKind } = engine.connectivity(), centres = engine.centres();
    const table = {
      id: [...cellId], wound: [...cellKind], x: [...cellId].map((_, k) => centres[2 * k]), y: [...cellId].map((_, k) => centres[2 * k + 1]),
    };
    const pushes = settings.activity.v0 > 0;
    for (const name of ['area', 'perimeter', 'shape', 'sides', 'pressure', 'shear', 'energy', 'speed', ...(pushes ? ['direction'] : [])]) table[name] = [...engine.cellValues(name)];
    return table;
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
