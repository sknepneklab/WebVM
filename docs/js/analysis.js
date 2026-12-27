// Quantities worked out from a series of snapshots. Runs in the worker.

import { Box } from './box.js';
import { BINS, PS, strength } from './order.js';

/** Follows the centres of cells through a periodic box and measures how far they have come. */
export class Tracker {
  constructor() {
    this.cells = new Map();
    this.box = new Box();
  }

  /** Start measuring from here. */
  mark(ids, kinds, centres, box, time) {
    this.cells.clear();
    this.box = box;
    this.start = time;
    this.add(ids, kinds, centres, (k) => this.cells.set(ids[k], { x: centres[2 * k], y: centres[2 * k + 1], ux: 0, uy: 0 }));
  }

  add(ids, kinds, centres, body) {
    for (let k = 0; k < ids.length; k++) if (kinds[k] === 0) body(k);
  }

  /** Leave cells out from now on, because their centres have jumped. */
  forget(ids) { for (const id of ids) this.cells.delete(id); }

  /** Mean-square displacement since the mark, without the drift of the whole tissue and the shear of the box. Cells born later do not count. */
  update(ids, kinds, centres, box) {
    const sheared = box.strain - this.box.strain;
    this.box = box;
    let n = 0, mx = 0, my = 0, m2 = 0;
    this.add(ids, kinds, centres, (k) => {
      const cell = this.cells.get(ids[k]);
      if (!cell) return;
      let [dx, dy] = box.fold(centres[2 * k] - cell.x, centres[2 * k + 1] - cell.y);
      dx -= sheared * (cell.y + dy / 2);
      cell.x = centres[2 * k];
      cell.y = centres[2 * k + 1];
      cell.ux += dx;
      cell.uy += dy;
      n++;
      mx += cell.ux;
      my += cell.uy;
      m2 += cell.ux ** 2 + cell.uy ** 2;
    });
    return n > 0 ? Math.max(0, m2 / n - (mx / n) ** 2 - (my / n) ** 2) : NaN;
  }
}

/** How much longer along y and shorter along x a group of cells has become: half the difference of the logarithms of both ratios. */
export function elongation(tensors) {
  return Object.fromEntries(Object.entries(tensors).map(([name, [xx, , yy]]) => [name, (yy - xx) / 2]));
}

/** Mean over cells, leaving out wounds. */
export function cellMean(values, kinds) {
  let sum = 0, n = 0;
  for (let k = 0; k < values.length; k++)
    if (kinds[k] === 0 && Number.isFinite(values[k])) {
      sum += values[k];
      n++;
    }
  return n > 0 ? sum / n : NaN;
}

/** Adds up the order of cell shapes over all cells and all instants since the last clear(). */
export class OrderStatistics {
  constructor() { this.clear(); }

  clear() {
    this.step = null;
    this.n = 0;
    this.sum = new Float64Array(PS.length);
    this.squares = new Float64Array(PS.length);
    this.counts = new Uint32Array(PS.length * BINS);
    this.radii = [];
    this.strengths = [];                                 // for each radius the sums over all instants, one per p
    this.instants = 0;
    this.due = 0;
  }

  /** Take in the cells as they are now. An instant counts once, however often its frame is sent. */
  add(order, step) {
    if (step === this.step) return;
    this.step = step;
    for (let k = 0; k < order.length / 10; k++) {
      if (Number.isNaN(order[10 * k])) continue;
      this.n++;
      PS.forEach((p, i) => {
        const q = strength(order, k, p);
        this.sum[i] += q;
        this.squares[i] += q * q;
        this.counts[i * BINS + Math.min(BINS - 1, Math.floor(q * BINS))]++;
      });
    }
  }

  /** The averages over circles take long in a large tissue. They are only measured again after ten times as long. */
  addDecay(measure, step) {
    const start = performance.now();
    if (this.instants && (start < this.due || step === this.measured)) return;
    const rows = measure();
    this.due = start + 11 * (performance.now() - start);
    this.measured = step;
    const radii = Array.from({ length: rows.length / 6 }, (_, k) => rows[6 * k]);
    if (radii.join() !== this.radii.join()) {            // the size of the cells has changed
      this.radii = radii;
      this.strengths = radii.map(() => new Float64Array(PS.length));
      this.instants = 0;
    }
    this.strengths.forEach((sums, k) => PS.forEach((_, i) => { sums[i] += rows[6 * k + 1 + i]; }));
    this.instants++;
  }

  result() {
    const mean = [...this.sum].map((s) => s / this.n);
    return {
      n: this.n, mean, deviation: mean.map((m, i) => Math.sqrt(Math.max(0, this.squares[i] / this.n - m * m))), counts: this.counts.slice(),
      radii: this.radii, strengths: this.strengths.map((sums) => [...sums].map((s) => s / this.instants)),
    };
  }
}

/** The mean strength of the order over all cells, one number for each p. */
export function meanOrder(order) {
  const sum = PS.map(() => 0);
  let n = 0;
  for (let k = 0; k < order.length / 10; k++) {
    if (Number.isNaN(order[10 * k])) continue;
    n++;
    PS.forEach((p, i) => { sum[i] += strength(order, k, p); });
  }
  return sum.map((s) => s / n);
}

/** All distances between values, less the means of row and column, plus the mean of all. */
function centred(values) {
  const n = values.length, d = new Float64Array(n * n), rows = new Float64Array(n);
  for (let i = 0; i < n; i++)
    for (let j = 0; j < n; j++) {
      d[i * n + j] = Math.abs(values[i] - values[j]);
      rows[i] += d[i * n + j] / n;
    }
  const all = rows.reduce((a, b) => a + b, 0) / n;
  for (let i = 0; i < n; i++) for (let j = 0; j < n; j++) d[i * n + j] += all - rows[i] - rows[j];
  return d;
}

/**
 * Do two quantities have anything to do with each other? The distance correlation of Székely, Rizzo & Bakirov, Ann.
 * Stat. 35, 2769 (2007), is 0 if they are independent and 1 if one follows from the other. For a finite sample it is
 * never quite 0. p is the share of random pairings of the same values in which it is at least as large.
 */
export function distanceCorrelation(x, y, pairings = 199, random = Math.random) {
  const n = x.length, a = centred(x), b = centred(y), order = Array.from({ length: n }, (_, i) => i);
  const product = (u, v, place) => {
    let sum = 0;
    for (let i = 0; i < n; i++) {
      const row = i * n, other = place[i] * n;
      let part = 0.5 * u[row + i] * v[other + place[i]];
      for (let j = 0; j < i; j++) part += u[row + j] * v[other + place[j]];
      sum += 2 * part;
    }
    return sum;
  };
  const together = product(a, b, order), scale = Math.sqrt(product(a, a, order) * product(b, b, order));
  if (!(scale > 0)) return { value: NaN, p: NaN };
  let asLarge = 1;
  const place = [...order];
  for (let k = 0; k < pairings; k++) {
    for (let i = n - 1; i > 0; i--) {
      const j = Math.floor(random() * (i + 1));
      [place[i], place[j]] = [place[j], place[i]];
    }
    if (product(a, b, place) >= together) asLarge++;
  }
  return { value: Math.sqrt(Math.max(0, together / scale)), p: asLarge / (pairings + 1) };
}
