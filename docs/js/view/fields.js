// Fields drawn over the cells: the flow of the tissue and tensors.
//
// Lengths on screen follow the largest values present, leaving out the most
// extreme few. They follow slowly, so that the picture does not flicker. The
// legend says what the longest arrow or bar stands for.

import { Box } from '../box.js';
import { direction, strength } from '../order.js';

const TRACERS = { least: 300, most: 1500, perCell: 1, trail: 14, speed: 3.5 };       // speed: cell sizes per second for the fastest

/** The value that is drawn at full length. */
class Unit {
  constructor() { this.reset(); }

  reset() { this.value = NaN; }

  follow(values) {
    const sorted = Float32Array.from(values).filter(Number.isFinite).sort();
    if (!sorted.length) return;
    const now = Math.max(1e-9, sorted[Math.floor(0.98 * (sorted.length - 1))]), near = now < 2 * this.value && now > this.value / 2;
    this.value = near ? this.value + 0.1 * (now - this.value) : now;
  }
}

/** The averaged velocity on a grid, as it comes from the engine. */
class Flow {
  constructor() {
    this.unit = new Unit();
    this.grid = null;
    this.tracers = [];
  }

  reset() {
    this.unit.reset();
    this.tracers = [];
  }

  /** The velocities are relative to the shear of the box. rate is what to add of it. */
  update(grid, box, rate) {
    this.grid = grid;
    this.box = box;
    this.rate = rate;
    const { v, nx, ny, y0, dy } = grid;
    this.inside = 0;
    const speeds = new Float32Array(v.length / 2);
    for (let j = 0, i = 0; j < ny; j++)
      for (let column = 0; column < nx; column++, i++) {
        speeds[i] = Math.hypot(v[2 * i] + rate * (y0 + j * dy), v[2 * i + 1]);
        if (Number.isFinite(speeds[i])) this.inside++;
      }
    this.unit.follow(speeds);
  }

  get still() { return !this.grid || !this.inside || !(this.unit.value > 1e-8); }

  /** Velocity at a point, or null outside the tissue. */
  at(x, y) {
    const { nx, ny, x0, y0, dx, dy, v } = this.grid, { periodic, tilt } = this.box, w = (y - y0) / dy, j = Math.floor(w), g = w - j;
    let vx = this.rate * y, vy = 0;
    for (const [b, share] of [[j, 1 - g], [j + 1, g]]) {
      const row = periodic ? Math.floor(b / ny) : 0, q = b - row * ny;              // copies in other rows are shifted by the shear
      const u = (x - row * tilt - x0) / dx, i = Math.floor(u), f = u - i;
      for (const [a, part] of [[i, 1 - f], [i + 1, f]]) {
        const p = periodic ? ((a % nx) + nx) % nx : a;
        if (p < 0 || q < 0 || p >= nx || q >= ny) return null;
        const k = 2 * (q * nx + p);
        if (Number.isNaN(v[k])) return null;
        vx += share * part * v[k];
        vy += share * part * v[k + 1];
      }
    }
    return [vx, vy];
  }

  // ------------------------------------------------------------- tracers

  /** A tracer at a random place in the tissue, or null if none was found. */
  #release(cellSize, grown) {
    const { nx, ny, x0, y0, dx, dy } = this.grid;
    for (let attempt = 0; attempt < 20; attempt++) {
      const x = x0 + (Math.random() * nx - 0.5) * dx, y = y0 + (Math.random() * ny - 0.5) * dy;
      if (!this.at(x, y)) continue;
      const tracer = { path: [x, y], left: 0.7 + 2.3 * Math.random() };
      // One that has been there for a while already, so that a picture that stands still shows trails as well
      if (grown) for (let i = 1; i < TRACERS.trail; i++) this.#move(tracer, 0.05, cellSize);
      return tracer;
    }
    return null;
  }

  #move(tracer, seconds, cellSize) {
    const { path } = tracer, x = path.at(-2), y = path.at(-1), v = this.at(x, y);
    if (!v) return false;
    const step = (TRACERS.speed * cellSize * seconds) / this.unit.value, fast = Math.hypot(v[0], v[1]) / this.unit.value;
    const cap = fast > 1.5 ? 1.5 / fast : 1;
    path.push(...this.box.fold(x + v[0] * step * cap, y + v[1] * step * cap));
    if (path.length > 2 * TRACERS.trail) path.splice(0, 2);
    return true;
  }

  /** Let the tracers go with the flow for a time on the clock. They move much faster than the cells do. */
  advance(seconds, cellSize, moving) {
    if (this.still) {
      this.tracers = [];
      return;
    }
    const wanted = Math.round(Math.min(TRACERS.most, Math.max(TRACERS.least, (TRACERS.perCell * this.inside * this.grid.dx * this.grid.dy) / cellSize ** 2)));
    if (moving)
      this.tracers = this.tracers.filter((tracer) => {
        tracer.left -= seconds;
        return tracer.left > 0 && this.#move(tracer, seconds, cellSize);
      });
    const fresh = !this.tracers.length;
    for (let missing = wanted - this.tracers.length; missing > 0; missing--) {
      const tracer = this.#release(cellSize, fresh);
      if (!tracer) break;
      this.tracers.push(tracer);
    }
    this.tracers.length = Math.min(this.tracers.length, wanted);
  }

  drawTracers(ink, camera, theme) {
    const bands = 3, per = Math.ceil(TRACERS.trail / bands), least = 3 / camera.scale;
    const moving = this.tracers.filter(({ path }) => Math.hypot(path.at(-2) - path[0], path.at(-1) - path[1]) > least);      // the others would be dots
    ink.lineCap = ink.lineJoin = 'round';
    for (const [width, colour] of [[3.4, (a) => theme.paper(0.5 * a)], [1.5, theme.ink]])
      for (let band = bands - 1; band >= 0; band--) {
        ink.beginPath();
        for (const { path } of moving) {
          const n = path.length / 2, last = n - 1 - band * per, first = Math.max(0, last - per);
          for (let i = first; i < last; i++) {
            const x = path[2 * i], y = path[2 * i + 1], x2 = path[2 * i + 2], y2 = path[2 * i + 3];
            if (this.box.jumps(x, y, x2, y2)) continue;
            if (i === first) ink.moveTo(...camera.toScreen(x, y));
            ink.lineTo(...camera.toScreen(x2, y2));
          }
        }
        ink.strokeStyle = colour([0.95, 0.6, 0.3][band]);
        ink.lineWidth = width;
        ink.stroke();
      }
  }

  // -------------------------------------------------------------- arrows

  drawArrows(ink, camera, theme) {
    if (this.still) return;
    const { nx, ny, x0, y0, dx, dy, v } = this.grid, every = Math.max(1, Math.ceil(22 / (dx * camera.scale))), room = every * dx * camera.scale;
    ink.beginPath();
    for (let j = Math.floor(((ny - 1) % every) / 2); j < ny; j += every)
      for (let i = Math.floor(((nx - 1) % every) / 2); i < nx; i += every) {
        const vx = v[2 * (j * nx + i)] + this.rate * (y0 + j * dy), vy = v[2 * (j * nx + i) + 1], strength = Math.min(1.4, Math.hypot(vx, vy) / this.unit.value), long = 1.15 * room * strength;
        if (!(long > 2.5)) continue;                          // also leaves out NaN, that is places outside the tissue
        const [x, y] = camera.toScreen(x0 + i * dx, y0 + j * dy);
        arrow(ink, x, y, Math.atan2(-vy, vx), long, Math.min(0.3 * room, 0.45 * long));
      }
    outlined(ink, theme, Math.max(1.2, Math.min(2.6, 0.075 * room)));
  }
}

/** Add an arrow to the path. The angle is that on screen. */
function arrow(ink, x, y, angle, long, head) {
  const tipX = x + long * Math.cos(angle), tipY = y + long * Math.sin(angle);
  ink.moveTo(x, y);
  ink.lineTo(tipX, tipY);
  for (const side of [-0.5, 0.5]) {
    ink.moveTo(tipX, tipY);
    ink.lineTo(tipX - head * Math.cos(angle + side), tipY - head * Math.sin(angle + side));
  }
}

/** Draw the path in ink with a rim of paper, so that it can be read on any colour. */
function outlined(ink, theme, width) {
  ink.lineCap = ink.lineJoin = 'round';
  ink.strokeStyle = theme.paper(0.7);
  ink.lineWidth = width + 2.2;
  ink.stroke();
  ink.strokeStyle = theme.ink(0.95);
  ink.lineWidth = width;
  ink.stroke();
}

/**
 * Tensors as bars. A bar shows only what has a direction: it lies along the axis with the larger of the two
 * principal values, and its length is half the difference of the two.
 */
class Tensors {
  constructor() {
    this.unit = new Unit();
    this.values = new Float32Array(0);
  }

  reset() {
    this.unit.reset();
    this.values = new Float32Array(0);
  }

  update(values, kind, spacing) {
    if (kind !== this.kind || spacing !== this.spacing) this.unit.reset();
    Object.assign(this, { values, kind, spacing });
    const sizes = new Float32Array(values.length / 5);
    for (let k = 0; k < sizes.length; k++) sizes[k] = Math.hypot((values[5 * k + 2] - values[5 * k + 4]) / 2, values[5 * k + 3]);
    this.unit.follow(sizes);
  }

  get none() { return !this.values.length || !(this.unit.value > 1e-8); }

  draw(ink, camera, theme) {
    if (this.none) return;
    const t = this.values, room = this.spacing * camera.scale;
    ink.beginPath();
    for (let k = 0; k < t.length; k += 5) {
      const across = (t[k + 2] - t[k + 4]) / 2, size = Math.hypot(across, t[k + 3]), half = 0.46 * room * Math.min(1.25, size / this.unit.value);
      if (!(half > 0.8)) continue;
      const angle = Math.atan2(t[k + 3], across) / 2, [x, y] = camera.toScreen(t[k], t[k + 1]), ux = half * Math.cos(angle), uy = -half * Math.sin(angle);
      ink.moveTo(x - ux, y - uy);
      ink.lineTo(x + ux, y + uy);
    }
    outlined(ink, theme, Math.max(1.2, Math.min(4, 0.09 * room)));
  }
}

/**
 * The order of the shape of each cell as a star with p legs. They point in the directions of the order, all stars are
 * equally large, and the weaker the order the more a star fades. On plain cells every p has a colour of its own.
 */
function drawDirectors(ink, camera, theme, { order, centres, p, cellSize, plain }) {
  const size = camera.scale * cellSize, leg = 0.33 * size, bands = 20, width = Math.max(1, Math.min(6, 0.085 * size));
  if (leg < 2) return;
  const cells = Array.from({ length: bands + 1 }, () => []);
  for (let k = 0; k < centres.length / 2; k++) {
    const q = strength(order, k, p);
    if (q >= 0) cells[Math.min(bands, Math.round(q * bands))].push(k);                  // leaves out NaN, that is wounds
  }
  ink.lineCap = 'round';
  cells.forEach((ks, band) => {
    if (!band || !ks.length) return;
    ink.beginPath();
    for (const k of ks) {
      const angle = direction(order, k, p), [x, y] = camera.toScreen(centres[2 * k], centres[2 * k + 1]);
      for (let i = 0; i < p; i++) {
        const a = angle + (2 * Math.PI * i) / p;
        ink.moveTo(x, y);
        ink.lineTo(x + leg * Math.cos(a), y - leg * Math.sin(a));
      }
    }
    if (!plain) {
      ink.strokeStyle = theme.paper((0.6 * band) / bands);
      ink.lineWidth = 1.9 * width;
      ink.stroke();
    }
    ink.strokeStyle = plain ? theme.order[p](band / bands) : theme.ink(band / bands);
    ink.lineWidth = width;
    ink.stroke();
  });
}

/** What the viewer needs of all this: keep up with the frames and draw. */
export class Fields {
  constructor() {
    this.flow = new Flow();
    this.tensors = new Tensors();
  }

  reset() {
    this.flow.reset();
    this.tensors.reset();
  }

  /** Take over what has come with a frame. */
  update(frame, view) {
    const { cellSize, shearRate } = frame.status;
    this.rate = view.withShear ? shearRate : 0;
    if (frame.flow) this.flow.update(frame.flow, new Box(frame.status), this.rate);
    this.hasFlow = !!frame.flow;
    if (frame.flow && view.flow === 'tracers') {
      const now = performance.now(), seconds = Math.min(0.08, (now - (this.last ?? now)) / 1000);
      this.last = now;
      this.flow.advance(seconds, cellSize, frame.running);
    } else this.flow.tracers = [];
    if (frame.tensors) this.tensors.update(frame.tensors, frame.tensorKind, (view.square > 1 ? view.square : 1) * cellSize);
    this.hasTensors = !!frame.tensors;
    this.directors = frame.directors && { order: frame.directors, centres: frame.centres, cellSize };
  }

  /** plain: are the cells drawn without colours? */
  draw(ink, camera, theme, view, plain) {
    ink.save();
    if (view.directors && this.directors) drawDirectors(ink, camera, theme, { ...this.directors, p: view.p, plain });
    if (this.hasTensors && view.tensors !== 'none') this.tensors.draw(ink, camera, theme);
    if (this.hasFlow && view.flow === 'arrows') this.flow.drawArrows(ink, camera, theme);
    if (this.hasFlow && view.flow === 'tracers') this.flow.drawTracers(ink, camera, theme);
    ink.restore();
  }
}

export const TENSORS = {
  stress: { label: 'Stress', bar: 'pull', about: 'the direction in which the cells pull most' },
  active: { label: 'Active stress', bar: 'pull', about: 'the direction in which the cells pull most because of their activity' },
  viscous: { label: 'Viscous stress', bar: 'pull', about: 'the direction in which friction between and inside the cells pulls most', needs: ({ wet }) => wet.enabled },
  strain: { label: 'Strain of the cells', bar: 'strain', about: 'the direction in which cells are longest' },
  rate: { label: 'Rate of deformation', bar: 'rate', about: 'the direction in which the tissue gets longer' },
  rearrangement: { label: 'Rate from rearrangements', bar: 'rate', about: 'the direction in which the tissue gets longer because cells change neighbours' },
};
