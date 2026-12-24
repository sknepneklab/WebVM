// The graphs of the page and the record of values behind them.

import { CELL_QUANTITIES, unpack } from '../view/colour.js';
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

  column(name, from = -Infinity) {
    const x = [], y = [];
    for (const row of this.rows)
      if (row.time >= from) {
        x.push(row.time);
        y.push(row[name]);
      }
    return { x, y };
  }
}

export const GRAPHS = {
  energy: {
    label: 'Energy per cell',
    make: () => new LineGraph('Energy per cell against time', { xLabel: 'time', yLabel: 'energy per cell', xName: 'time', yName: 'energy per cell', least: 1e-5 }),
    fill: (graph, app) => graph.set([app.history.column('energy')]),
  },
  shape: {
    label: 'Mean shape index',
    make: () => new LineGraph('Mean shape index against time', {
      xLabel: 'time', yLabel: 'mean P/√A', xName: 'time', yName: 'mean shape index', least: 0.05, reference: { value: 3.81, name: 'transition 3.81' },
    }),
    fill: (graph, app) => graph.set([app.history.column('shape')]),
  },
  exchanges: {
    label: 'Neighbour exchanges',
    make: () => new LineGraph('Neighbour exchanges per cell against time', { xLabel: 'time', yLabel: 'T1s per cell', xName: 'time', yName: 'T1s per cell', least: 0.05 }),
    fill: (graph, app) => graph.set([app.history.column('exchanges')]),
  },
  msd: {
    label: 'Displacement of cells',
    make: () => new LineGraph('Mean-square displacement of cells against time since the start of the measurement', {
      xLabel: 'time since start of measurement', yLabel: '⟨Δr²⟩ / cell area', xName: 'elapsed', yName: 'cell areas', log: true,
    }),
    fill: (graph, app) => {
      const { x, y } = app.history.column('msd', app.frame?.markedAt);
      const start = app.frame?.markedAt ?? 0;
      graph.set([...app.pastRuns.map((run) => ({ ...run, past: true })), { x: x.map((t) => t - start), y, name: app.measured }]);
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
    const name = app.scene.view.cells, quantity = CELL_QUANTITIES[name], values = app.frame?.cellValues, kind = app.viewer.geometry.c?.cellKind;
    if (!quantity || !values || values.length !== kind?.length) return graph.set([]);
    const cells = values.filter((v, k) => kind[k] === 0 && Number.isFinite(v)), scale = app.viewer.cellScale, colours = app.viewer.cellTable;
    if (!cells.length || !colours) return graph.set([]);
    let low, high, n;
    if (quantity.discrete) {
      low = Math.min(...cells) - 0.5;
      high = Math.max(...cells) + 0.5;
      n = high - low;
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
    graph.set(bars, { xLabel: quantity.label.toLowerCase(), discrete: quantity.discrete });
  };
  return graph;
}
