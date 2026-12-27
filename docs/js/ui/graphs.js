// The graphs of the page and the record of values behind them.

import { BINS, PS, density, showsOrder, strength, subscript } from '../order.js';
import { movesCentres, shearMode } from '../scene.js';
import { shownQuantity, unpack } from '../view/colour.js';
import { h } from './dom.js';
import { BarGraph, LineGraph } from './graph.js';

const MOST = 1200;                 // samples kept; beyond that every second one is dropped

/** Values against time, thinned out as a run gets long. */
export class History {
  constructor() { this.clear(); }

  clear() {
    this.every = 1;
    this.count = 0;
    this.rows = [];
    this.cutAt = null;                                   // time of the first wound
  }

  add(row) {
    if (row.woundArea > 0) this.cutAt ??= row.time;
    const last = this.rows.at(-1);
    if (last && row.time <= last.time) {                 // paused, or a setting changed at the same instant
      if (row.time === last.time) this.rows[this.rows.length - 1] = row;
      return;
    }
    if (this.count++ % this.every) return;
    this.rows.push(row);
    if (this.rows.length < MOST) return;
    this.rows = this.rows.filter((_, i) => i % 2 === 0);
    this.every *= 2;
  }

  /** One value against another, from a given time on. */
  column(name, from = -Infinity, against = 'time') {
    const x = [], y = [];
    for (const row of this.rows)
      if (row.time >= from) {
        x.push(row[against]);
        y.push(row[name]);
      }
    return { x, y };
  }
}

/** Names of runs without the settings that all of them share. */
function shortNames(names) {
  const parts = names.map((name) => name.split(', '));
  return parts.map((own, i) => own.filter((part) => !parts.every((other) => other.includes(part))).join(', ') || names[i]);
}

/** A run of the vertex model has no special name, unless there is one of the other model next to it. */
const nameModels = (names) => names.map((name) => (names.some((n) => n.includes('centres move')) && !name.includes('centres move') ? `${name}, vertices move` : name));

/** The names of the lines, for a graph that has several. A name can come with its colour, as the name of a variable in the style sheet. */
export const graphKey = (spec) => spec.key && h('div', { class: 'graph__key' }, ...spec.key.map((entry) => {
  const [name, colour] = [entry].flat();
  return h('span', {}, h('i', colour ? { style: `border-color: var(${colour}); border-top-style: solid` } : {}), name);
}));

/** One line for each p of the order of cell shapes, always in the same colour. */
const orderKey = (letter) => PS.map((p) => [letter + subscript(p), `--order-${p}`]);
const orderLines = (letter, line) => PS.map((p, i) => ({ ...line(p, i), label: letter + subscript(p), tone: 3 + i }));
const orderShown = (app) => showsOrder(app.scene.view);

/** In quasi-static shear there is no time. The strain takes its place. */
export const clock = (app) => (shearMode(app.scene) === 'quasistatic' ? 'strain' : 'time');
const against = (app) => ({ xLabel: clock(app), xName: clock(app) });
const column = (app, name) => app.history.column(name, -Infinity, clock(app));

export const GRAPHS = {
  density: {
    label: 'Distribution of the order',
    key: orderKey('q'),
    needs: orderShown,
    make: () => new LineGraph('Distribution of the strength of the order over cells, one line for each p', {
      xLabel: 'strength of the order', yLabel: 'probability density', xName: 'strength', yName: 'density', least: 1, ends: { x: [0, 1] }, wait: 'No cells yet',
    }),
    fill: (graph, app) => {
      const now = app.frame?.orders;
      graph.set(now?.n ? orderLines('q', (p, i) => density(now.counts.subarray(i * BINS, (i + 1) * BINS), now.deviation[i], app.frame.status.cells)) : []);
    },
  },
  order: {
    label: 'Mean order of the cells',
    key: orderKey('q̄'),
    needs: orderShown,
    make: () => new LineGraph('Mean strength of the order over all cells, one line for each p', { xLabel: 'time', yLabel: 'mean strength', xName: 'time', yName: 'mean strength', least: 0.1 }),
    fill: (graph, app) => graph.set(orderLines('q̄', (p) => column(app, `q${p}`)), against(app)),
  },
  pair: {
    label: 'q₆ against q₂',
    needs: orderShown,
    make: () => new LineGraph('Hexatic order against nematic order, one point for each cell', {
      xLabel: 'nematic order q₂', yLabel: 'hexatic order q₆', xName: 'q₂', yName: 'q₆', ends: { x: [0, 1], y: [0, 1] }, wait: 'No cells yet',
    }),
    fill: (graph, app) => {
      const order = app.frame?.order, ids = app.viewer.geometry.c?.cellId, x = [], y = [], names = [];
      for (let k = 0; order && k < order.length / 10; k++) {
        if (Number.isNaN(order[10 * k])) continue;
        x.push(strength(order, k, 2));
        y.push(strength(order, k, 6));
        names.push(`cell ${ids[k]}`);
      }
      graph.set([{ x, y, names, cloud: true }]);
    },
  },
  decay: {
    label: 'Order averaged over circles',
    key: orderKey('Q̄'),
    needs: orderShown,
    make: () => new LineGraph('Strength of the order averaged over circles, against their radius, one line for each p', {
      xLabel: 'radius of the circles / cell radius', yLabel: 'mean |Q|', xName: 'cell radii', yName: 'mean strength', log: true, wait: 'This tissue is too small',
    }),
    fill: (graph, app) => {
      const { radii = [], strengths = [] } = app.frame?.orders ?? {};
      graph.set(orderLines('Q̄', (p, i) => ({ x: radii, y: strengths.map((s) => s[i]) })));
    },
  },
  energy: {
    label: 'Energy per cell',
    make: () => new LineGraph('Energy per cell against time', { xLabel: 'time', yLabel: 'energy per cell', xName: 'time', yName: 'energy per cell', least: 1e-5 }),
    fill: (graph, app) => graph.set([column(app, 'energy')], against(app)),
  },
  shape: {
    label: 'Mean shape index',
    make: () => new LineGraph('Mean shape index against time', {
      xLabel: 'time', yLabel: 'mean P/√A', xName: 'time', yName: 'mean shape index', least: 0.05, reference: { value: 3.81, name: 'transition 3.81' },
    }),
    fill: (graph, app) => graph.set([column(app, 'shape')], against(app)),
  },
  exchanges: {
    label: 'Neighbour exchanges',
    make: () => new LineGraph('Neighbour exchanges per cell against time', { xLabel: 'time', yLabel: 'T1s per cell', xName: 'time', yName: 'T1s per cell', least: 0.05 }),
    fill: (graph, app) => graph.set([column(app, 'exchanges')], against(app)),
  },
  msd: {
    label: 'Displacement of cells',
    make: () => new LineGraph('Mean-square displacement of cells against time since the start of the measurement', {
      xLabel: 'time since start of measurement', yLabel: '⟨Δr²⟩ / cell area', xName: 'elapsed', yName: 'cell areas', log: true,
    }),
    fill: (graph, app) => {
      const { x, y } = app.history.column('msd', app.frame?.markedAt);
      const start = app.frame?.markedAt ?? 0, names = shortNames(nameModels([...app.pastRuns.map((run) => run.name), app.measured]));
      graph.set([...app.pastRuns.map((run, i) => ({ ...run, name: names[i], past: true })), { x: x.map((t) => t - start), y, name: names.at(-1) }]);
    },
  },
  wound: {
    label: 'Area of wounds',
    make: () => new LineGraph('Total area of wounds against time', {
      xLabel: 'time since the first cut', yLabel: 'area / cell area', xName: 'time', yName: 'cell areas', least: 0.5, wait: 'Cut the tissue and press Run',
    }),
    fill: (graph, app) => {
      const start = app.history.cutAt ?? Infinity, { x, y } = app.history.column('woundArea', start);
      graph.set([{ x: x.map((t) => t - start), y }]);
    },
  },
  elongation: {
    label: 'Elongation of the active cells',
    key: ['total', 'by changing neighbours', 'by changing shape'],
    make: () => new LineGraph('Elongation of the active cells against time', { xLabel: 'time', yLabel: 'longer along y', xName: 'time', yName: 'total', least: 0.02 }),
    fill: (graph, app) => graph.set([['elongation', 'total'], ['byNeighbours', 'by changing neighbours'], ['byShape', 'by changing shape']]
      .map(([name, label], tone) => ({ ...column(app, name), label, tone, dashed: tone === 2 })).reverse(), against(app)),
  },
  stress: {
    label: 'Stress against strain',
    needs: (app) => shearMode(app.scene) !== 'none' || app.shear.curve.x.length > 0,
    make: () => new LineGraph('Shear stress against shear strain', { xLabel: 'shear strain γ', yLabel: 'shear stress', xName: 'strain', yName: 'shear stress', least: 1e-7 }),
    fill: (graph, app) => {
      const curves = app.shear.curves(), names = shortNames(curves.map((c) => c.name ?? ''));
      graph.set(curves.map((c, i) => ({ ...c, name: curves.length > 1 && c.name ? names[i] : '' })));
    },
  },
  moduli: {
    label: 'G′ and G″ against frequency',
    key: ['storage modulus G′', 'loss modulus G″'],
    needs: (app) => shearMode(app.scene) === 'oscillating',
    make: () => new LineGraph('Storage and loss modulus against the angular frequency of the shear', {
      xLabel: 'angular frequency ω', yLabel: 'modulus', xName: 'frequency', yName: 'modulus', log: true, wait: 'Measure over many frequencies to fill this graph',
    }),
    fill: (graph, app) => graph.set(app.shear.spectrum()),
  },
  rest: {
    label: 'Energy at rest',
    key: ['if the vertices move', 'if the centres move'],
    needs: (app) => app.scene.view.graph === 'rest' || movesCentres(app.scene) || app.rest.curves().length > 0,
    about: 'Nine disordered tissues of 100 cells for each p₀, without push or noise, after at most 10000 steps towards rest. Every dot is a tissue, and the lines go through the medians. The vertical axis is logarithmic. Energies below 10⁻⁸ count as zero and are drawn there.',
    make: () => new LineGraph('Energy per cell of a tissue at rest against the target shape index, for moving vertices and for moving cell centres', {
      xLabel: 'target shape index p₀', yLabel: 'energy per cell', xName: 'p₀', yName: 'energy per cell', log: 'y', wait: 'Press Compare the two models',
    }),
    fill: (graph, app) => graph.set(app.rest.curves(), { wait: app.rest.measuring ? 'Bringing tissues to rest …' : 'Press Compare the two models' }),
  },
  barrier: {
    label: 'Energy along the T1',
    make: () => new LineGraph('Energy against the length of the driven junction', {
      xLabel: 'junction length (negative: before the flip)', yLabel: 'energy above start', xName: 'length', yName: 'energy above start', least: 0.01,
      wait: 'Run a T1 to record its energy', mark: { x: 0, name: 'flip' },
    }),
    fill: (graph, app) => graph.set(app.t1.curves()),
  },
};

export function histogram(app) {
  const graph = new BarGraph('Distribution over cells', {});
  graph.fill = () => {
    const quantity = shownQuantity(app.scene), values = app.frame?.cellValues, kind = app.viewer.geometry.c?.cellKind;
    if (!quantity || quantity.names || !values || values.length !== kind?.length) return graph.set([]);
    const { cells: shown, p } = app.scene.view;
    if (app.frame.cells !== shown || (shown === 'order' && app.frame.p !== p)) return graph.set([]);              // the colour has just been changed, and the frame is older
    const cells = values.filter((v, k) => kind[k] === 0 && Number.isFinite(v)), scale = app.viewer.cellScale, colours = app.viewer.cellTable;
    if (!cells.length || !colours) return graph.set([]);
    let low, high, n;
    if (quantity.discrete) {
      low = Math.min(...cells) - 0.5;
      high = Math.max(...cells) + 0.5;
      n = high - low;
    } else if (quantity.cyclic) {
      [low, high, n] = [-180, 180, 18];
    } else {
      low = cells.reduce((a, b) => Math.min(a, b));
      high = cells.reduce((a, b) => Math.max(a, b));
      if (high - low < 1e-6 * Math.max(1e-6, Math.abs(high))) [low, high] = [low - Math.max(1e-6, 0.01 * Math.abs(low)), high + Math.max(1e-6, 0.01 * Math.abs(high))];
      n = 16;
    }
    const bars = Array.from({ length: n }, (_, i) => {
      const from = low + (i * (high - low)) / n, to = low + ((i + 1) * (high - low)) / n;
      return { from, to, count: 0, colour: unpack(scale.colour((from + to) / 2, colours)) };
    });
    for (const v of cells) bars[Math.min(n - 1, Math.floor(((v - low) / (high - low)) * n))].count++;
    graph.set(bars, { xLabel: quantity.label.toLowerCase() + (quantity.unit ? ` (${quantity.unit})` : ''), discrete: quantity.discrete });
  };
  return graph;
}
