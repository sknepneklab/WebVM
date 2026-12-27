// Turning numbers into colours.
//
// Quantities with a natural reference value (a target, zero, the rigidity
// transition) use two hues that meet at that value. Directions use a ramp that
// ends where it starts. All others use one ramp.

import { PS, P_NAMES, subscript } from '../order.js';
import { usesMyosin } from '../scene.js';

const hex = (s) => [1, 3, 5].map((i) => parseInt(s.slice(i, i + 2), 16));

const RAMPS = {
  viridis: ['#440154', '#482878', '#3e4a89', '#31688e', '#26828e', '#1f9e89', '#35b779', '#6dcd59', '#b4de2c', '#fde725'],
  blues: ['#e3effa', '#b6d5f8', '#84b9f3', '#519ced', '#257de0', '#1b64be', '#0f4a96', '#0b2f63'],
  // From left (-180°) over down, right and up back to left. Up is light and down is dark, so it does not take colour vision.
  directions: ['#3d8fc9', '#4a5bb5', '#5b3a8e', '#a9477f', '#e07b39', '#efb03c', '#ece268', '#74c08d', '#3d8fc9'],
  diverging: ['#2166ac', '#4393c3', '#92c5de', '#d1e5f0', '#f7f7f2', '#fddbc7', '#f4a582', '#d6604d', '#b2182b'],
  pair: ['#d9e2ea', '#d9803f'],
  myosin: ['#e6d6d0', '#e3aca8', '#d87a84', '#c04568', '#8f1650', '#560838'],
  // From the colour of a plain cell to the colour of this p. Both are also in css/app.css.
  order2: ['#e6dfcf', '#d99f00'],
  order3: ['#e6dfcf', '#d9480f'],
  order4: ['#e6dfcf', '#b3125f'],
  order5: ['#e6dfcf', '#6a45e0'],
  order6: ['#e6dfcf', '#3d9ae8'],
};
const DARK = {
  blues: ['#1b2a40', '#1d4370', '#1f5ea3', '#2f7dcc', '#5597dd', '#86b8ec', '#bcd9f7', '#e8f3fd'],
  diverging: ['#7db8ea', '#5a93c8', '#47709a', '#3f5270', '#3a3f4a', '#6b4a4c', '#9c5550', '#cf6558', '#f2806e'],
  pair: ['#33414f', '#d9803f'],
  myosin: ['#3a3240', '#6b3956', '#a2446f', '#d36084', '#f0929c', '#ffd6d0'],
  order2: ['#2b3646', '#d29d00'],
  order3: ['#2b3646', '#e04e08'],
  order4: ['#2b3646', '#c82470'],
  order5: ['#2b3646', '#7658ec'],
  order6: ['#2b3646', '#3e9ce4'],
};

/** 256 colours of a ramp, each packed the way WebGL reads four bytes. */
function table(stops) {
  const rgb = stops.map(hex), out = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    const u = (i / 255) * (rgb.length - 1), k = Math.min(rgb.length - 2, Math.floor(u)), f = u - k;
    const [r, g, b] = rgb[k].map((v, c) => Math.round(v + f * (rgb[k + 1][c] - v)));
    out[i] = pack(r, g, b);
  }
  return out;
}

export const pack = (r, g, b, a = 255) => ((a << 24) | (b << 16) | (g << 8) | r) >>> 0;
export const packHex = (s) => pack(...hex(s));
export const unpack = (c) => `rgb(${c & 255}, ${(c >> 8) & 255}, ${(c >> 16) & 255})`;

const tables = new Map();
export function ramp(name, dark) {
  const key = `${name}:${dark}`;
  if (!tables.has(key)) tables.set(key, table((dark && DARK[name]) || RAMPS[name]));
  return tables.get(key);
}

// needs: a condition on the scene without which the quantity means nothing. range: fixed ends of the scale.
// ramp: its own colours. ofActive: only means something next to an active cell.
// centre: the reference value of a two-hue scale. floor: smallest half-width, so that numerical dust is not blown up.
export const CELL_QUANTITIES = {
  shape: { label: 'Shape index', symbol: 'P/√A', centre: () => 3.81, floor: () => 0.05, note: 'transition 3.81', below: 'compact', above: 'elongated' },
  area: { label: 'Area', symbol: 'A', centre: (m) => m.A0, floor: (m) => 0.05 * m.A0, note: 'A0', below: 'compressed', above: 'stretched' },
  perimeter: { label: 'Perimeter', symbol: 'P' },
  pressure: { label: 'Pressure', symbol: 'Π', centre: () => 0, floor: (m) => 0.02 * m.kA * m.A0, note: '0', below: 'tension', above: 'pressure' },
  shear: { label: 'Shear stress', symbol: 'σ', zero: true },
  energy: { label: 'Energy', symbol: 'E', zero: true },
  speed: { label: 'Speed', symbol: 'v', zero: true },
  direction: { label: 'Direction of the push', cyclic: ['←', '↓', '→', '↑', '←'], unit: '°', needs: (scene) => scene.activity.v0 > 0 },
  sides: { label: 'Number of neighbours', discrete: true },
  type: { label: 'Active and passive cells', names: ['passive', 'active'] },
  myosin: { label: 'Myosin', symbol: 'm', range: [0, 1], ramp: 'myosin', needs: usesMyosin },
  alignment: { label: 'Strength of the axis', symbol: 'S', range: [0, 1], needs: (scene) => scene.activity.zeta !== 0 },
  divergence: { label: 'Spreading', symbol: '∇·v', centre: () => 0, floor: () => 1e-4, note: '0', below: 'converging', above: 'spreading' },
  rotation: { label: 'Rotation', symbol: '∇×v', centre: () => 0, floor: () => 1e-4, note: '0', below: 'clockwise', above: 'counter-clockwise' },
  order: { label: 'Order of the shape' },                 // stands for one of those below
};

/** The order for each p, of single cells and averaged over circles. */
const ORDERS = Object.fromEntries(PS.map((p) => [p, ['q', 'Q'].map((letter) => ({
  label: `${P_NAMES[p][0].toUpperCase()}${P_NAMES[p].slice(1)} order${letter === 'Q' ? ', averaged' : ''}`, symbol: letter + subscript(p), range: [0, 1], ramp: `order${p}`,
}))]));
export const orderQuantity = ({ p, radius }) => ORDERS[p][radius > 0 ? 1 : 0];
export const JUNCTION_QUANTITIES = {
  tension: { label: 'Junction tension', symbol: 'T', centre: () => 0, floor: (m) => 0.02 * m.kP * Math.sqrt(m.A0), note: '0', below: 'pushes', above: 'pulls' },
  length: { label: 'Junction length', symbol: 'ℓ', zero: true },
  myosin: { label: 'Myosin on junctions', symbol: 'm', range: [0, 1], ramp: 'myosin', needs: usesMyosin, ofActive: true },
};

const SIDES = { few: 3, many: 9 };

/** The quantity to colour cells by at the moment, if there is any. */
export const shownQuantity = (scene) => (scene.view.cells === 'order' ? orderQuantity(scene.view) : available(CELL_QUANTITIES[scene.view.cells], scene));
export const shownOnJunctions = (scene) => available(JUNCTION_QUANTITIES[scene.view.junctions], scene);
const available = (quantity, scene) => (quantity?.needs && !quantity.needs(scene) ? undefined : quantity);

/** A colour scale that adapts to the data, or stays put while it is held. */
export class ColourScale {
  constructor() {
    this.reset();
    this.held = false;
  }

  reset() {
    this.low = NaN;
    this.high = NaN;
  }

  /** Find the range that covers all but the most extreme few values. */
  adapt(values, quantity, mechanics) {
    if (quantity !== this.quantity) this.reset();          // the old range means nothing for another quantity
    this.quantity = quantity;
    if (quantity.discrete) {
      [this.low, this.high, this.centre] = [SIDES.few, SIDES.many, 6];
      return;
    }
    this.centre = quantity.centre?.(mechanics);
    const range = quantity.cyclic ? [-180, 180] : quantity.names ? [0, quantity.names.length - 1] : quantity.range;
    if (range) {
      [this.low, this.high] = range;
      return;
    }
    const sorted = Float32Array.from(values).filter(Number.isFinite).sort();
    if (!sorted.length || (this.held && Number.isFinite(this.low))) return;
    const at = (q) => sorted[Math.round(q * (sorted.length - 1))];
    let low = at(0.02), high = at(0.98);
    if (this.centre !== undefined) {
      const half = Math.max(Math.abs(low - this.centre), Math.abs(high - this.centre), quantity.floor(mechanics));
      [low, high] = [this.centre - half, this.centre + half];
    } else {
      if (quantity.zero) low = 0;
      if (!(high > low)) high = low + Math.max(1e-6, 0.1 * Math.abs(low));
    }
    // Follow slowly, so the picture does not flicker, but jump if the range is far off.
    const width = this.high - this.low;
    const near = Math.abs(low - this.low) + Math.abs(high - this.high) < 2 * width;
    const f = near ? 0.08 : 1;
    this.low = Number.isFinite(this.low) ? this.low + f * (low - this.low) : low;
    this.high = Number.isFinite(this.high) ? this.high + f * (high - this.high) : high;
  }

  table(map, dark) {
    return ramp(this.quantity.ramp ?? (this.quantity.cyclic ? 'directions' : this.quantity.names ? 'pair' : this.centre !== undefined ? 'diverging' : map), dark);
  }

  /** Packed colour of one value. */
  colour(value, colours) {
    const u = (value - this.low) / (this.high - this.low);
    return colours[Math.max(0, Math.min(255, Math.round(255 * u)))];
  }
}
