// A scene is everything needed to set up the page: tissue, mechanics, activity, dynamics, view.
// Examples, exported files and the page itself all use this one format.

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
    mechanics: { A0: 1, p0: 3.7, kA: 1, kP: 1, woundTension: 0, outlineTension: 0 },
    activity: { v0: 0, Dr: 0.5 },
    dynamics: { dt: 0.02, friction: 1, noise: 0, stepsPerFrame: 10 },
    flips: { enabled: true, minLength: 0.03, newLength: 0.045 },
    growth: { daughtersGrow: true, rate: 0.1, step: 1.3 },
    view: {
      cells: 'shape', junctions: 'plain', map: 'viridis', lineWidth: 1, copies: true, box: true, trails: false,
      centres: false, arrows: 'direction', graph: 'none',
    },
  };
}

// Limits of every number. The controls use them, and so does the check of an imported file.
export const LIMITS = {
  tissue: {
    cells: [7, 5000], cellArea: [0.05, 100], aspect: [0.2, 5], boxX: [2, 1000], boxY: [2, 1000], relax: [0, 100],
    seed: [0, 4294967295],
  },
  mechanics: { A0: [0.01, 400], p0: [0, 6], kA: [0, 100], kP: [0, 100], woundTension: [-5, 20], outlineTension: [-5, 20] },
  activity: { v0: [0, 10], Dr: [0, 100] },
  dynamics: { dt: [0.0001, 0.2], friction: [0.01, 100], noise: [0, 1], stepsPerFrame: [1, 500] },
  flips: { minLength: [0.001, 0.3], newLength: [0.002, 0.5] },
  growth: { rate: [0.001, 10], step: [1.01, 4] },
  view: { lineWidth: [0, 4] },
};

const CHOICES = {
  tissue: { boundary: ['periodic', 'open'], sizeBy: ['cell', 'box'], lattice: ['random', 'hexagonal'], shape: ['disc', 'rectangle'] },
  view: {
    cells: ['plain', 'shape', 'area', 'perimeter', 'pressure', 'shear', 'energy', 'speed', 'direction', 'sides'],
    junctions: ['plain', 'tension', 'length'],
    map: ['viridis', 'blues'],
    arrows: ['none', 'direction', 'velocity'],
    graph: ['none', 'energy', 'shape', 'exchanges', 'msd', 'barrier', 'wound'],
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
  for (const group of ['tissue', 'mechanics', 'activity', 'dynamics', 'flips', 'growth', 'view']) {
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
  return scene;
}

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
