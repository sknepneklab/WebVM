// The picture of the tissue: two canvases on top of each other, and the pointer.
//
// WebGL draws cells and junctions. A 2D canvas above it holds everything else:
// the box, trails, the selection and whatever the current tool wants to show.

import { PS } from '../order.js';
import { Camera } from './camera.js';
import { Geometry } from './geometry.js';
import { Painter } from './gl.js';
import { ColourScale, pack, shownOnJunctions, shownQuantity } from './colour.js';
import { Fields } from './fields.js';

const TRAIL_LENGTH = 90;           // frames
const COPY_FADE = 0.62;            // how far periodic copies fade into the background

/** Add the shear of the box to velocities that are relative to it. */
function withShear(velocities, centres, rate) {
  return velocities.map((v, i) => (i % 2 ? v : v + rate * centres[i + 1]));
}

export class Viewer {
  constructor(stage, app) {
    this.stage = stage;
    this.app = app;
    this.base = stage.querySelector('#tissueCanvas');
    this.over = stage.querySelector('#overlayCanvas');
    this.ink = this.over.getContext('2d');
    this.painter = new Painter(this.base);
    this.camera = new Camera();
    this.geometry = new Geometry();
    this.cellScale = new ColourScale();
    this.junctionScale = new ColourScale();
    this.fields = new Fields();     // flow and tensors
    this.tint = new Map();          // cell id -> packed colour, on top of the normal colouring
    this.painters = [];             // extra functions (ink, viewer) that draw on the overlay
    this.trails = new Map();
    this.pointer = null;
    this.fresh = false;
    this.fps = NaN;
    this.readTheme();
    new ResizeObserver(() => this.#resize()).observe(stage);
    this.#listen();
  }

  // ------------------------------------------------------------ appearance

  readTheme() {
    const probe = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
    const css = getComputedStyle(document.documentElement);
    const read = (name) => {
      probe.fillStyle = '#000';
      probe.fillStyle = css.getPropertyValue(name).trim();
      probe.fillRect(0, 0, 1, 1);
      return [...probe.getImageData(0, 0, 1, 1).data].slice(0, 3);
    };
    this.dark = document.documentElement.dataset.theme === 'dark';
    const text = (rgb, a = 1) => `rgba(${rgb.join(', ')}, ${a})`;
    const [paper, ink, ember, plain, wound, danger] = ['--paper', '--fg-1', '--ember', '--cell-plain', '--cell-wound', '--err'].map(read);
    this.theme = {
      background: paper.map((v) => v / 255), plain: pack(...plain), wound: pack(...wound), junction: pack(...ink),
      ink: (a) => text(ink, a), ember: (a) => text(ember, a), paper: (a) => text(paper, a), danger: (a) => text(danger, a),
      lose: css.getPropertyValue('--chart-1').trim(), gain: css.getPropertyValue('--chart-2').trim(),
      active: css.getPropertyValue('--active-region').trim(),
      order: Object.fromEntries(PS.map((p) => [p, read(`--order-${p}`)]).map(([p, rgb]) => [p, (a) => text(rgb, a)])),
    };
    this.invalidate();
  }

  #resize() {
    const { width, height } = this.stage.getBoundingClientRect();
    this.ratio = Math.min(3, window.devicePixelRatio || 1);
    for (const canvas of [this.base, this.over]) {
      canvas.width = Math.max(1, Math.round(width * this.ratio));
      canvas.height = Math.max(1, Math.round(height * this.ratio));
    }
    this.camera.resize(width, height);
    if (this.geometry.c && this.camera.following) this.fit();
    this.#draw();                                  // at once: changing the size has emptied the canvases
  }

  fit() {
    this.camera.following = true;
    if (this.geometry.c) this.#fitTo(this.geometry.bounds());
    this.invalidate();
    this.app.emit('view');
  }

  #fitTo(bounds) {
    const margin = this.geometry.box.periodic ? 0.05 : this.app.scene.mechanics.holdOutline ? 0.04 : 0.12;      // a free tissue can spread
    this.camera.fit(bounds, margin, this.covered ?? 0);
  }

  /** Tell how much of the picture is covered at the right, in pixels. */
  cover(width) {
    if (width === this.covered) return;
    this.covered = width;
    if (this.camera.following) this.fit();
  }

  // ---------------------------------------------------------------- frames

  show(frame) {
    const newTissue = frame.tissue !== this.geometry.tissue;
    this.geometry.update(frame);
    this.geometry.tissue = frame.tissue;
    this.frame = frame;
    if (newTissue) {
      this.trails.clear();
      this.cellScale.reset();
      this.junctionScale.reset();
      this.fields.reset();
      this.fit();
    }
    this.fields.update(frame, this.app.scene.view);
    this.#rememberTrails(frame);
    this.fresh = true;
    this.invalidate();
  }

  #rememberTrails(frame) {
    if (!this.app.scene.view.trails) {
      if (this.trails.size) this.trails.clear();
      return;
    }
    if (!frame.running && this.trails.size) return;
    const { cellId, cellKind } = this.geometry.c;
    const alive = new Set();
    for (let k = 0; k < cellId.length; k++) {
      if (cellKind[k] !== 0) continue;
      alive.add(cellId[k]);
      if (!this.trails.has(cellId[k])) this.trails.set(cellId[k], []);
      const trail = this.trails.get(cellId[k]);
      trail.push(frame.centres[2 * k], frame.centres[2 * k + 1]);
      if (trail.length > 2 * TRAIL_LENGTH) trail.splice(0, 2);
    }
    for (const id of this.trails.keys()) if (!alive.has(id)) this.trails.delete(id);
  }

  invalidate() {
    if (this.waiting) return;
    this.waiting = true;
    requestAnimationFrame((now) => {
      this.waiting = false;
      this.#draw();
      if (!this.fresh) return;
      this.fresh = false;
      if (this.lastFrame) {
        const fps = 1000 / Math.max(1, now - this.lastFrame);
        this.fps = Number.isFinite(this.fps) ? 0.9 * this.fps + 0.1 * fps : fps;
      }
      this.lastFrame = now;
      this.app.emit('drawn');
    });
  }

  // --------------------------------------------------------------- drawing

  /** Draw a line between two points of the tissue, in every copy. */
  traceLine(x1, y1, x2, y2) {
    this.ink.beginPath();
    for (const copy of this.copies) {
      this.ink.moveTo(...this.camera.toScreen(x1 + copy.x, y1 + copy.y));
      this.ink.lineTo(...this.camera.toScreen(x2 + copy.x, y2 + copy.y));
    }
  }

  /** Where the tissue is drawn: once, or for a periodic tissue as often as it takes to fill the window. */
  #copies() {
    const { box } = this.geometry, { lx, ly, tilt } = box, copies = [];
    if (box.periodic && this.app.scene.view.copies) {
      const [x0, y1] = this.camera.toWorld(0, 0), [x1, y0] = this.camera.toWorld(this.camera.width, this.camera.height);
      const from = (v, l) => Math.max(-3, Math.floor((v - l) / l + 0.5)), to = (v, l) => Math.min(3, Math.ceil((v + l) / l - 0.5));
      for (let j = from(y0, ly); j <= to(y1, ly); j++)
        for (let i = from(x0 - j * tilt, lx); i <= to(x1 - j * tilt, lx); i++)
          if (i || j) {
            const [x, y] = box.shift(i, j);
            copies.push({ x, y, fade: COPY_FADE });
          }
    }
    copies.push({ x: 0, y: 0, fade: 0 });
    return copies;
  }

  #colours() {
    const { view, mechanics } = this.app.scene;
    const g = this.geometry, { cellId, cellKind } = g.c;
    if (!(this.cellColours?.length >= g.numCells)) this.cellColours = new Uint32Array(2 * g.numCells);
    if (!(this.junctionColours?.length >= g.numJunctions)) {
      this.junctionColours = new Uint32Array(2 * g.numJunctions);
      this.junctionWidths = new Float32Array(2 * g.numJunctions);
    }
    const values = this.frame.cellValues, quantity = shownQuantity(this.app.scene);
    this.cellTable = null;
    if (quantity && values?.length === g.numCells) {
      const cells = values.filter((_, k) => cellKind[k] === 0);
      this.cellScale.adapt(cells, quantity, mechanics);
      this.cellTable = this.cellScale.table(view.map, this.dark);
    }
    for (let k = 0; k < g.numCells; k++) {
      let colour = this.theme.plain;
      if (cellKind[k] !== 0) colour = this.theme.wound;
      else if (this.cellTable) colour = this.cellScale.colour(values[k], this.cellTable);
      this.cellColours[k] = this.tint.get(cellId[k]) ?? colour;
    }

    // Lines keep their width relative to the cells, within limits.
    const width = view.lineWidth * Math.max(0.6, Math.min(5, 0.055 * this.camera.scale * this.frame.status.cellSize));
    const lengths = this.frame.junctionValues, kind = shownOnJunctions(this.app.scene);
    this.junctionTable = null;
    if (kind && lengths?.length === g.numJunctions) {
      this.junctionScale.adapt(lengths, kind, mechanics);
      this.junctionTable = this.junctionScale.table(view.map, this.dark);
    }
    const { cellType, junctionCells } = g.c;
    for (let j = 0; j < g.numJunctions; j++) {
      const coloured = this.junctionTable && (!kind.ofActive || cellType[junctionCells[2 * j]] > 0 || cellType[junctionCells[2 * j + 1]] > 0);
      this.junctionColours[j] = coloured ? this.junctionScale.colour(lengths[j], this.junctionTable) : this.theme.junction;
      this.junctionWidths[j] = coloured ? 2 * width : kind?.ofActive ? 0.5 * width : width;
    }
  }

  #draw() {
    const { ink, camera, geometry } = this;
    if (!this.ratio) return;
    ink.setTransform(this.ratio, 0, 0, this.ratio, 0, 0);
    ink.clearRect(0, 0, camera.width, camera.height);
    if (!geometry.c) {
      this.painter.draw({ geometry, background: this.theme.background });
      return;
    }
    if (camera.following && this.fresh && !geometry.box.periodic) this.#follow();
    this.copies = this.#copies();
    this.#colours();
    this.painter.draw({
      geometry, camera, ratio: this.ratio, background: this.theme.background, cellColours: this.cellColours,
      junctionColours: this.junctionColours, junctionWidths: this.junctionWidths, copies: this.copies,
    });
    const { view } = this.app.scene;
    if (view.box && geometry.box.periodic) this.#drawBox();
    if (view.region) this.#drawRegion();
    if (view.links) this.#drawLinks();
    if (view.trails) this.#drawTrails();
    if (view.centres) this.#drawCentres();
    if (this.frame.cellVectors) this.#drawArrows();
    this.fields.draw(ink, camera, this.theme, view, !this.cellTable);
    for (const paint of this.painters) paint(ink, this);
    this.app.emit('coloured');
  }

  /** An open tissue can outgrow the window. Zoom out smoothly until it fits again. */
  #follow() {
    const [x0, y0, x1, y1] = this.geometry.bounds();
    const [left, top] = this.camera.toScreen(x0, y1), [right, bottom] = this.camera.toScreen(x1, y0);
    if (Math.min(left, top, this.camera.width - right, this.camera.height - bottom) < 0.02 * this.camera.height) this.#fitTo([x0, y0, x1, y1]);
  }

  #drawBox() {
    const { box } = this.geometry, { lx, ly } = box, { ink, camera } = this;
    const outline = (shiftX, shiftY) => ink.strokeRect(...camera.toScreen(shiftX - lx / 2, shiftY + ly / 2), lx * camera.scale, ly * camera.scale);
    ink.save();
    ink.lineWidth = 1.25;
    ink.setLineDash([7, 5]);
    // Under shear the copies above and below slide past, so they get an outline too.
    if (this.app.scene.view.copies && box.strain !== 0) {
      ink.strokeStyle = this.theme.ink(0.3);
      for (const j of [-1, 1]) for (const i of [-1, 0, 1]) outline(...box.shift(i, j));
    }
    ink.strokeStyle = this.theme.ink(0.55);
    outline(0, 0);
    ink.restore();
  }

  /** A line around the active cells, if only some cells are active. */
  #drawRegion() {
    const { ink, camera, geometry: g } = this, { cellType, cellKind, junctionCells } = g.c;
    const active = (k) => k >= 0 && cellKind[k] === 0 && cellType[k] !== 0, size = camera.scale * this.frame.status.cellSize;
    let some = false, others = false;
    for (let k = 0; k < cellType.length && !(some && others); k++) if (cellKind[k] === 0) cellType[k] !== 0 ? (some = true) : (others = true);
    if (!some || !others) return;
    ink.save();
    ink.beginPath();
    for (let m = 0; m < g.numSegments; m++) {
      const j = g.segmentJunction[m];
      if (active(junctionCells[2 * j]) === active(junctionCells[2 * j + 1])) continue;
      const s = g.segments;
      ink.moveTo(...camera.toScreen(s[4 * m], s[4 * m + 1]));
      ink.lineTo(...camera.toScreen(s[4 * m + 2], s[4 * m + 3]));
    }
    ink.lineCap = 'round';
    ink.strokeStyle = this.theme.active;
    ink.lineWidth = Math.max(2, Math.min(6, 0.2 * size));
    ink.stroke();
    ink.restore();
  }

  #drawTrails() {
    const { ink, camera, geometry: { box } } = this;
    ink.save();
    ink.lineWidth = 1.6;
    ink.lineJoin = 'round';
    const bands = 4, step = Math.ceil(TRAIL_LENGTH / bands);
    for (let band = 0; band < bands; band++) {
      ink.strokeStyle = this.theme.ink(0.75 - (0.6 * band) / (bands - 1));
      ink.beginPath();
      for (const trail of this.trails.values()) {
        const n = trail.length / 2, last = n - 1 - band * step, first = Math.max(0, last - step);
        for (let i = first; i < last; i++) {
          const x = trail[2 * i], y = trail[2 * i + 1], x2 = trail[2 * i + 2], y2 = trail[2 * i + 3];
          if (box.jumps(x, y, x2, y2)) continue;
          ink.moveTo(...camera.toScreen(x, y));
          ink.lineTo(...camera.toScreen(x2, y2));
        }
      }
      ink.stroke();
    }
    ink.restore();
  }

  /** A line from the centre of each cell to those of its neighbours. If the centres move, these are the edges of the Delaunay triangles. */
  #drawLinks() {
    const { ink, camera, geometry: g } = this, { cellKind, junctionCells } = g.c, { box, points: p } = g;
    ink.save();
    ink.beginPath();
    const line = (a, b) => {
      ink.moveTo(...camera.toScreen(p[2 * a], p[2 * a + 1]));
      ink.lineTo(...camera.toScreen(...box.near(p[2 * b], p[2 * b + 1], p[2 * a], p[2 * a + 1])));
    };
    for (let j = 0; j < g.numJunctions; j++) {
      const a = junctionCells[2 * j], b = junctionCells[2 * j + 1];
      if (a < 0 || b < 0 || cellKind[a] !== 0 || cellKind[b] !== 0) continue;
      line(a, b);
      if (box.jumps(p[2 * a], p[2 * a + 1], p[2 * b], p[2 * b + 1])) line(b, a);        // it leaves the box on one side and comes back on the other
    }
    ink.strokeStyle = this.theme.ink(0.5);
    ink.lineWidth = 1;
    ink.stroke();
    ink.restore();
  }

  #drawCentres() {
    const { ink, camera } = this, { cellKind } = this.geometry.c, size = Math.max(1.8, Math.min(4, 0.07 * camera.scale * this.frame.status.cellSize));
    ink.fillStyle = this.theme.ink(0.8);
    ink.beginPath();
    for (let k = 0; k < this.geometry.numCells; k++) {
      if (cellKind[k] !== 0) continue;
      const [x, y] = camera.toScreen(this.geometry.points[2 * k], this.geometry.points[2 * k + 1]);
      ink.moveTo(x + size, y);
      ink.arc(x, y, size, 0, 2 * Math.PI);
    }
    ink.fill();
  }

  /** The direction in which each cell pushes itself, or its velocity. */
  #drawArrows() {
    const { ink, camera, frame } = this, { cellKind, cellLeaving } = this.geometry.c, { centres } = this.geometry;
    const velocity = frame.arrows === 'velocity', v = velocity && this.fields.rate ? withShear(frame.cellVectors, centres, this.fields.rate) : frame.cellVectors, size = camera.scale * frame.status.cellSize;
    if (v.length !== 2 * this.geometry.numCells || size < 5) return;
    // Velocities are drawn relative to that of a free push, so that one can see when cells are stuck.
    // Without a push the fastest cells set the scale.
    let unit = 1;
    if (velocity) {
      const speeds = Float32Array.from({ length: v.length / 2 }, (_, k) => Math.hypot(v[2 * k], v[2 * k + 1])).sort();
      unit = this.app.scene.activity.v0 || Math.max(1e-6, speeds[Math.floor(0.95 * (speeds.length - 1))]);
    }
    ink.save();
    ink.beginPath();
    for (let k = 0; k < cellKind.length; k++) {
      const strength = Math.min(1.5, Math.hypot(v[2 * k], v[2 * k + 1]) / unit);
      if (cellKind[k] !== 0 || (!velocity && cellLeaving[k]) || strength * size < 2) continue;
      const long = (velocity ? 1 : 0.55) * size * strength, angle = Math.atan2(-v[2 * k + 1], v[2 * k]), ux = Math.cos(angle), uy = Math.sin(angle);
      const [cx, cy] = camera.toScreen(centres[2 * k], centres[2 * k + 1]), back = velocity ? 0 : 0.5;      // a velocity starts at the centre
      const x = cx + (1 - back) * long * ux, y = cy + (1 - back) * long * uy, head = Math.min(0.2 * size, 0.45 * long);
      ink.moveTo(cx - back * long * ux, cy - back * long * uy);
      ink.lineTo(x, y);
      for (const side of [-0.55, 0.55]) {
        ink.moveTo(x, y);
        ink.lineTo(x - head * Math.cos(angle + side), y - head * Math.sin(angle + side));
      }
    }
    ink.lineCap = ink.lineJoin = 'round';
    const width = Math.max(1, Math.min(2.5, 0.05 * size));
    ink.strokeStyle = this.theme.paper(0.65);
    ink.lineWidth = 2.6 * width;
    ink.stroke();
    ink.strokeStyle = this.theme.ink(0.95);
    ink.lineWidth = width;
    ink.stroke();
    ink.restore();
  }

  /** Make a path of the outlines of cells, in every copy of the tissue. */
  traceCells(ks) {
    this.ink.beginPath();
    for (const k of ks) {
      const points = this.geometry.polygon(k);
      for (const copy of this.copies) {
        points.forEach(([x, y], i) => this.ink[i ? 'lineTo' : 'moveTo'](...this.camera.toScreen(x + copy.x, y + copy.y)));
        this.ink.closePath();
      }
    }
  }

  traceJunction(j) {
    const s = this.geometry.segment(j);
    this.ink.beginPath();
    if (!s) return;
    for (const copy of this.copies) {
      this.ink.moveTo(...this.camera.toScreen(s[0] + copy.x, s[1] + copy.y));
      this.ink.lineTo(...this.camera.toScreen(s[2] + copy.x, s[3] + copy.y));
    }
  }

  // --------------------------------------------------------------- pointer

  /** What lies under a point on the screen. */
  look(sx, sy) {
    const [x, y] = this.camera.toWorld(sx, sy), g = this.geometry;
    if (!g.c) return { sx, sy, x, y, cell: -1, junction: -1 };
    const reach = Math.min(7 / this.camera.scale, 0.2 * this.frame.status.cellSize);
    return { sx, sy, x, y, cell: g.cellAt(x, y), junction: g.junctionAt(x, y, reach) };
  }

  #listen() {
    const canvas = this.over;
    const at = (event) => {
      const rect = canvas.getBoundingClientRect();
      return { ...this.look(event.clientX - rect.left, event.clientY - rect.top), shift: event.shiftKey, alt: event.altKey };
    };
    const touches = new Map();
    let down = null;

    canvas.addEventListener('blur', () => canvas.classList.remove('by-pointer'));
    canvas.addEventListener('pointerdown', (event) => {
      canvas.classList.add('by-pointer');            // the frame that marks the focus is for the keyboard
      canvas.setPointerCapture(event.pointerId);
      if (document.activeElement !== canvas) document.activeElement?.blur();      // so that shortcuts do not end up in a control
      const p = at(event);
      if (event.pointerType === 'touch') touches.set(event.pointerId, p);
      if (touches.size === 2) {                    // two fingers: move and zoom
        if (down?.tool) this.app.tool.cancel?.();
        down = null;
        return;
      }
      const pans = event.button !== 0 || this.app.panning;
      if (event.button === 2) return;
      down = { p, moved: false, tool: !pans && this.app.tool.start?.(p) === true, pans };
      if (down.tool) this.invalidate();
    });

    canvas.addEventListener('pointermove', (event) => {
      const p = at(event);
      if (touches.has(event.pointerId) && touches.size === 2) {
        const [a, b] = [...touches.values()], other = a === touches.get(event.pointerId) ? b : a, before = touches.get(event.pointerId);
        const d0 = Math.hypot(before.sx - other.sx, before.sy - other.sy), d1 = Math.hypot(p.sx - other.sx, p.sy - other.sy);
        this.camera.pan((p.sx - before.sx) / 2, (p.sy - before.sy) / 2);
        this.camera.zoomAt((p.sx + other.sx) / 2, (p.sy + other.sy) / 2, d1 / Math.max(1, d0));
        touches.set(event.pointerId, p);
        this.app.emit('view');
        this.invalidate();
        return;
      }
      if (touches.has(event.pointerId)) touches.set(event.pointerId, p);
      this.pointer = p;
      if (down) {
        const dx = p.sx - down.p.sx, dy = p.sy - down.p.sy;
        if (!down.moved && Math.hypot(dx, dy) < 4) return;
        if (down.tool) this.app.tool.drag(p);
        else {
          const last = down.last ?? down.p;
          this.camera.pan(p.sx - last.sx, p.sy - last.sy);
          canvas.classList.add('is-dragging');
          this.app.emit('view');
        }
        down.moved = true;
        down.last = p;
      }
      this.app.emit('hover', p);
      this.invalidate();
    });

    const up = (event) => {
      const p = at(event), was = down;
      touches.delete(event.pointerId);
      down = null;
      canvas.classList.remove('is-dragging');
      if (!was) return;
      if (event.type === 'pointercancel') this.app.tool.cancel?.();
      else if (was.tool && was.moved) this.app.tool.end(p);
      else if (!was.moved && !was.pans) {
        this.app.tool.cancel?.();
        this.app.tool.click?.(p);
      }
      if (event.pointerType === 'touch') this.pointer = null;
      this.invalidate();
    };
    canvas.addEventListener('pointerup', up);
    canvas.addEventListener('pointercancel', up);
    canvas.addEventListener('pointerleave', () => {
      this.pointer = null;
      this.app.emit('hover', null);
      this.invalidate();
    });
    canvas.addEventListener('wheel', (event) => {
      event.preventDefault();
      const p = at(event), lines = event.deltaMode === 1 ? 16 : 1;
      this.camera.zoomAt(p.sx, p.sy, Math.exp(-event.deltaY * lines * (event.ctrlKey ? 0.01 : 0.0016)));
      this.app.emit('view');
      this.invalidate();
    }, { passive: false });
    canvas.addEventListener('contextmenu', (event) => event.preventDefault());
  }

  /** The picture as one canvas, for export. */
  compose() {
    this.#draw();
    const out = document.createElement('canvas');
    out.width = this.base.width;
    out.height = this.base.height;
    const ink = out.getContext('2d');
    ink.drawImage(this.base, 0, 0);
    ink.drawImage(this.over, 0, 0);
    return out;
  }
}
