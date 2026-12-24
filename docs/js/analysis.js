// Quantities worked out from a series of snapshots. Runs in the worker.

/** Follows the centres of cells through a periodic box and measures how far they have come. */
export class Tracker {
  constructor() {
    this.cells = new Map();
    this.box = [0, 0];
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

  /** Mean-square displacement since the mark, without the drift of the whole tissue. Cells born later do not count. */
  update(ids, kinds, centres) {
    const [lx, ly] = this.box;
    let n = 0, mx = 0, my = 0, m2 = 0;
    this.add(ids, kinds, centres, (k) => {
      const cell = this.cells.get(ids[k]);
      if (!cell) return;
      let dx = centres[2 * k] - cell.x, dy = centres[2 * k + 1] - cell.y;
      if (lx > 0) dx -= lx * Math.round(dx / lx);
      if (ly > 0) dy -= ly * Math.round(dy / ly);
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
