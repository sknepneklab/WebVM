// A scene is everything needed to set up the page: tissue, mechanics, activity, dynamics, view.
// Examples, exported files and the page itself all use this one format.

import { ORDER_GRAPHS, PS } from './order.js';

export const FORMAT = 'vertex-model-scene';
export const VERSION = 1;

export function defaultScene() {
  return {
    format: FORMAT,
    version: VERSION,
    id: 'free',
    label: 'Free exploration',
    tissue: {
      boundary: 'periodic', cells: 300, sizeBy: 'cell', cellArea: 1, aspect: 1, boxX: 20, boxY: 15,
      lattice: 'random', relax: 5, shape: 'disc', seed: 1, settle: false,
    },
    // What moves: the vertices (the vertex model), or the centres of the cells (the active vertex model, only for periodic
    // tissues). Centres that are closer than range, in units of the cell size, can be made to repel each other.
    model: { moves: 'vertices', repulsion: 0, range: 0.4 },
    mechanics: { A0: 1, p0: 3.7, kA: 1, kP: 1, woundTension: 0, outlineTension: 0, holdOutline: false },
    // Self-propulsion acts on all cells. The active stress acts on the active ones: all of them, or a crescent
    // given by two circles, whose sizes are in units of the radius of the tissue.
    activity: { v0: 0, Dr: 0.5, zeta: 0, axis: 'shape', which: 'all', outer: 0.75, inner: 0.9, separation: 0.34 },
    myosin: { feedback: true, tau: 20, shells: 2, start: 'x' },
    dynamics: { dt: 0.02, friction: 1, noise: 0, stepsPerFrame: 10 },
    // Friction between and inside cells. If it is on, dynamics.friction and dynamics.noise have no effect.
    wet: { enabled: false, contact: 1, side: 0, shape: 1, surface: 0, inMyosin: true },
    // Only a periodic tissue can be sheared. gamma = amplitude sin(2 pi t/period), or rate t, or one step after the other
    // with the tissue at rest in between.
    shear: { mode: 'none', amplitude: 0.01, period: 20, rate: 0.02, step: 0.005 },
    flips: { enabled: true, minLength: 0.03, newLength: 0.045 },
    growth: { daughtersGrow: true, rate: 0.1, step: 1.3 },
    view: {
      cells: 'shape', junctions: 'plain', map: 'viridis', lineWidth: 1, copies: true, box: true, trails: false,
      centres: false, links: false, arrows: 'direction', region: true, flow: 'none', tensors: 'none', square: 3, memory: 5, withShear: false, graph: 'none',
      p: 2, directors: false, radius: 0,
    },
  };
}

// Limits of every number. The controls use them, and so does the check of an imported file.
export const LIMITS = {
  tissue: {
    cells: [7, 5000], cellArea: [0.05, 100], aspect: [0.2, 5], boxX: [2, 1000], boxY: [2, 1000], relax: [0, 100],
    seed: [0, 4294967295],
  },
  model: { repulsion: [0, 1000], range: [0.05, 1] },
  mechanics: { A0: [0.01, 400], p0: [0, 6], kA: [0, 100], kP: [0, 100], woundTension: [-5, 20], outlineTension: [-5, 20] },
  activity: { v0: [0, 10], Dr: [0, 100], zeta: [-10, 10], outer: [0.05, 1.5], inner: [0, 3], separation: [0, 3] },
  myosin: { tau: [0.1, 1000], shells: [0, 10] },
  dynamics: { dt: [0.0001, 0.2], friction: [0.01, 100], noise: [0, 1], stepsPerFrame: [1, 500] },
  wet: { contact: [0, 1000], side: [0, 1000], shape: [0, 1000], surface: [0, 100] },
  shear: { amplitude: [1e-6, 2], period: [0.01, 100000], rate: [-10, 10], step: [0.0001, 0.05] },
  flips: { minLength: [0.001, 0.3], newLength: [0.002, 0.5] },
  growth: { rate: [0.001, 10], step: [1.01, 4] },
  view: { lineWidth: [0, 4], square: [1, 20], memory: [0.1, 1000], radius: [0, 100] },
};

const CHOICES = {
  tissue: { boundary: ['periodic', 'open'], sizeBy: ['cell', 'box'], lattice: ['random', 'hexagonal'], shape: ['disc', 'rectangle'] },
  model: { moves: ['vertices', 'centres'] },
  activity: { axis: ['shape', 'myosin', 'both'], which: ['all', 'crescent'] },
  myosin: { start: ['x', 'even'] },
  shear: { mode: ['none', 'oscillating', 'steady', 'quasistatic'] },
  view: {
    cells: ['plain', 'shape', 'area', 'perimeter', 'pressure', 'shear', 'energy', 'speed', 'direction', 'sides', 'type', 'myosin', 'alignment',
      'divergence', 'rotation', 'order'],
    junctions: ['plain', 'tension', 'length', 'myosin'],
    map: ['viridis', 'blues'],
    arrows: ['none', 'direction', 'velocity'],
    flow: ['none', 'arrows', 'tracers'],
    tensors: ['none', 'stress', 'active', 'viscous', 'strain', 'rate', 'rearrangement'],
    graph: ['none', 'energy', 'shape', 'exchanges', 'msd', 'stress', 'moduli', 'barrier', 'wound', 'elongation', 'rest', ...ORDER_GRAPHS],
    p: PS,
  },
};

export const clone = (value) => JSON.parse(JSON.stringify(value));

/** Fill a partial scene up with defaults and check it. Throws with a reason the user can read. */
export function readScene(source) {
  if (!source || typeof source !== 'object' || Array.isArray(source)) throw new Error('This file does not contain a scene.');
  if (source.format !== FORMAT) throw new Error(`This is not a ${FORMAT} file.`);
  if (source.version !== VERSION) throw new Error(`Version ${source.version} of the scene format is not supported.`);
  const scene = defaultScene();
  for (const key of ['id', 'label']) if (typeof source[key] === 'string') scene[key] = source[key].slice(0, 120);
  for (const group of ['tissue', 'model', 'mechanics', 'activity', 'myosin', 'dynamics', 'wet', 'shear', 'flips', 'growth', 'view']) {
    const given = source[group] ?? {};
    if (typeof given !== 'object') throw new Error(`"${group}" is not a group of settings.`);
    for (const [key, value] of Object.entries(given)) {
      if (!Object.hasOwn(scene[group], key)) throw new Error(`Unknown setting: ${group}.${key}`);
      const expected = typeof scene[group][key];
      if (typeof value !== expected) throw new Error(`${group}.${key} should be a ${expected}.`);
      const limits = LIMITS[group]?.[key];
      if (limits && !(value >= limits[0] && value <= limits[1]))
        throw new Error(`${group}.${key} must be between ${limits[0]} and ${limits[1]}.`);
      const choices = CHOICES[group]?.[key];
      if (choices && !choices.includes(value)) throw new Error(`${group}.${key} must be one of: ${choices.join(', ')}.`);
      scene[group][key] = value;
    }
  }
  if (movesCentres(scene) && (scene.tissue.boundary !== 'periodic' || scene.shear.mode !== 'none' || scene.wet.enabled))
    throw new Error('Cell centres can only move in a periodic tissue, without shear and without friction between cells.');
  return scene;
}

/** Is this the active vertex model, in which the centres of the cells move and the vertices follow? */
export const movesCentres = ({ model }) => model.moves === 'centres';

/** Do the cells use myosin at all? They do if it gives the active stress its axis. */
export const usesMyosin = ({ activity }) => activity.axis !== 'shape';

/** How the box is sheared. An open tissue cannot be. */
export const shearMode = ({ tissue, shear }) => (tissue.boundary === 'periodic' ? shear.mode : 'none');

/** Steps in one cycle of oscillating shear, as in engine/src/shear.cpp. */
export const stepsPerCycle = (period, dt) => 40 * Math.max(3, Math.ceil(period / (40 * dt) - 1e-9));

/** Cell area and aspect ratio that follow from the way the size is given. */
export function tissueOptions(tissue) {
  const options = {
    boundary: tissue.boundary, cells: Math.round(tissue.cells), cellArea: tissue.cellArea, aspect: tissue.aspect,
    lattice: tissue.lattice, relax: Math.round(tissue.relax), shape: tissue.shape, seed: tissue.seed,
  };
  if (tissue.sizeBy === 'box') {
    const disc = tissue.boundary === 'open' && tissue.shape === 'disc';
    options.cellArea = (disc ? (Math.PI / 4) * tissue.boxX ** 2 : tissue.boxX * tissue.boxY) / options.cells;
    options.aspect = disc ? 1 : tissue.boxX / tissue.boxY;
  }
  return options;
}
