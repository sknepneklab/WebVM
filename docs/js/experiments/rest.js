// Compares the energy that is left when a tissue has come to rest, for a range
// of target shape indices, if the vertices move and if the cell centres move.
//
// For each point several small tissues are relaxed from a disordered start. The
// graph shows each of them and their median, because between p0 = 3.85 and 4 the
// result depends on the tissue: a cell with four sides cannot have a shape index
// below 4. The worker does this with tissues of its own, so the one on screen
// does not change.

import { tissueOptions } from '../scene.js';

const TARGETS = [3.6, 3.7, 3.8, 3.85, 3.9, 3.95, 4, 4.1, 4.2];
const TISSUES = 9, CELLS = 100, MOST = 10000;      // tissues for each point, cells in each, and iterations towards rest
const LEAST = 1e-8;                         // energies below this count as zero
const MODELS = ['vertices', 'centres'];

/** What the result depends on. */
const conditions = ({ tissue, mechanics: { A0, kA, kP }, flips }) => JSON.stringify([tissueOptions(tissue).cellArea, tissue.relax, A0, kA, kP, flips]);

export class RestExperiment {
  constructor(app) {
    this.app = app;
    this.forget();
  }

  forget() {
    this.stop();
    this.conditions = '';
    this.targets = [];
    this.energies = { vertices: [], centres: [] };         // for each target those of all tissues, from low to high
  }

  /** Give up a measurement that is under way. What it has found so far stays. */
  stop() {
    this.run = null;
  }

  get measuring() { return !!this.run; }

  async measure() {
    const { app } = this, run = {};
    this.forget();
    this.run = run;
    this.conditions = conditions(app.scene);
    app.emit('rest');
    try {
      await app.pause();
      for (const p0 of TARGETS) {
        const found = {};
        for (const moves of MODELS) {
          const energies = [];
          for (let seed = 1; seed <= TISSUES; seed++) {
            energies.push(await app.engine.send('rest', { moves, p0, cells: CELLS, seed, most: MOST }));
            if (this.run !== run) return;
            if (this.conditions !== conditions(app.scene)) return this.forget();        // the settings have changed on the way
          }
          found[moves] = energies.map((e) => Math.max(LEAST, e)).sort((a, b) => a - b);
        }
        this.targets.push(p0);
        for (const moves of MODELS) this.energies[moves].push(found[moves]);
      }
    } finally {
      if (this.run === run) this.run = null;
      app.emit('rest');
    }
  }

  /** A small dot for each tissue and lines through the medians. They only count for the settings they were measured with. */
  curves() {
    if (this.conditions !== conditions(this.app.scene) || !this.targets.length) return [];
    const tissues = MODELS.map((moves, tone) => ({
      x: this.targets.flatMap((p0) => Array(TISSUES).fill(p0 + (tone ? 0.008 : -0.008))),          // side by side
      y: this.energies[moves].flat(), tone, cloud: true,
    }));
    const medians = MODELS.map((moves, tone) => ({ x: this.targets, y: this.energies[moves].map((e) => e[(TISSUES - 1) / 2]), label: `if the ${moves} move`, tone }));
    return [...tissues, ...medians];
  }
}
