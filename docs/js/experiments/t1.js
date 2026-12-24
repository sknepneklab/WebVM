// Pushes one junction through a T1, colours the four cells involved, says what
// is happening and records the energy along the way.

import { packHex } from '../view/colour.js';

const SPEED = 0.05;                // cell sizes per unit time; slow enough for the rest of the tissue to keep up

const CAPTIONS = {
  shrinking: ['Shrinking', 'The blue cells share the marked junction. As it gets shorter, the cells around it are pushed out of shape and the energy rises.'],
  growing: ['Flip', 'The junction has turned by 90°. The blue cells have lost contact, and the orange cells now touch. The new junction grows.'],
  done: ['Done', 'The new junction has found its own length and has been let go. This change of neighbours is a T1 transition.'],
  failed: ['Stopped', 'The junction is no longer there, or it was not able to flip.'],
};

export class T1Experiment {
  constructor(app) {
    this.app = app;
    this.past = [];
    this.clear();
    app.on('frame', (frame) => this.#follow(frame));
    app.on('tissue', () => this.stop());
  }

  clear() {
    this.phase = 'idle';
    this.x = [];
    this.y = [];
  }

  get active() { return this.phase === 'shrinking' || this.phase === 'growing'; }

  /** Put the present tint and caption away. */
  stop() {
    if (this.phase === 'idle') return;
    this.app.viewer.tint.clear();
    this.app.caption(null);
    this.phase = 'idle';
  }

  /** Drive a junction, given by its id. */
  async start(junction, { speed = SPEED, zoom = false } = {}) {
    const { app } = this;
    await app.engine.send('drive', { junction, speed });
    if (this.x.length > 1) this.past = [...this.past, { x: this.x, y: this.y, name: this.name }].slice(-3);
    this.clear();
    this.phase = 'starting';
    this.junction = junction;
    this.name = `p₀ = ${app.scene.mechanics.p0}`;
    this.energy = app.frame.status.energy;
    if (zoom) {
      const s = app.viewer.geometry.segment(app.viewer.geometry.placeOfJunction.get(junction)), size = 3.2 * app.frame.status.cellSize;
      const x = (s[0] + s[2]) / 2, y = (s[1] + s[3]) / 2;
      app.viewer.camera.focus([x - size, y - size, x + size, y + size]);
      app.emit('view');
    }
  }

  forget() {
    this.stop();
    this.past = [];
    this.clear();
  }

  curves() {
    return [...this.past.map((run) => ({ ...run, past: true })), { x: this.x, y: this.y, name: this.name }];
  }

  /** A junction near the middle of the tissue that may flip and is not unusually short or long. */
  async pick() {
    const { app } = this, g = app.viewer.geometry, size = app.frame.status.cellSize;
    const candidates = [];
    for (let j = 0; j < g.numJunctions; j++) {
      const [x1, y1, x2, y2] = g.segment(j), length = Math.hypot(x2 - x1, y2 - y1) / size;
      if (length > 0.45 && length < 0.9) candidates.push([Math.hypot((x1 + x2) / 2, (y1 + y2) / 2), g.c.junctionId[j]]);
    }
    candidates.sort((a, b) => a[0] - b[0]);
    return candidates.map((c) => c[1]);
  }

  /** Take hold of the most central junction that lets itself be driven. */
  async startAnywhere(options) {
    for (const id of await this.pick())
      try {
        return await this.start(id, options);
      } catch { /* this one may not flip; try the next */ }
    throw new Error('No junction in this tissue can flip.');
  }

  #follow(frame) {
    const { driven } = frame, { app } = this;
    if (this.phase === 'idle' || driven.phase === 'idle' || driven.junction !== this.junction) return;
    if (driven.phase !== this.phase) {
      const first = this.phase === 'starting';
      this.phase = driven.phase;
      if (first) {
        const { lose, gain } = app.viewer.theme;
        app.viewer.tint = new Map(driven.cells.map((id, i) => [id, packHex(i < 2 ? lose : gain)]));
      }
      app.caption(...CAPTIONS[driven.phase]);
      if (driven.phase === 'done') setTimeout(() => app.emit('t1done'), 0);
      // In the example the last caption stays. After a flip by hand it makes room again.
      if (!this.active && app.scene.id !== 't1') setTimeout(() => { if (!this.active && this.phase !== 'starting') this.stop(); }, 5000);
    }
    if (this.active && driven.length !== this.x.at(-1)) {
      this.x.push(driven.length);
      this.y.push(frame.status.energy - this.energy);
    }
  }

  /** Mark the driven junction. */
  paint(ink, viewer) {
    if (!this.active && this.phase !== 'starting') return;
    const j = viewer.geometry.placeOfJunction.get(this.junction);
    if (j === undefined) return;
    viewer.traceJunction(j);
    ink.save();
    ink.lineCap = 'round';
    ink.strokeStyle = viewer.theme.paper(0.95);
    ink.lineWidth = 9;
    ink.stroke();
    ink.strokeStyle = viewer.theme.ember(1);
    ink.lineWidth = 5;
    ink.stroke();
    ink.restore();
  }
}
