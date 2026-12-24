// From the engine's arrays to shapes on a plane.
//
// In a periodic box a cell can lie across the edge. Here every cell is put
// back together around its centre, and a junction between two cells that end
// up on opposite sides of the picture is drawn at both places.

const nearest = (d, l) => (l > 0 ? d - l * Math.round(d / l) : d);

export class Geometry {
  constructor() {
    this.tissue = -1;
    this.c = null;               // connectivity
    this.box = [0, 0];
    this.corners = new Float32Array(0);        // x, y for every entry of cellVertices
    this.segments = new Float32Array(0);       // x1, y1, x2, y2
    this.segmentJunction = new Int32Array(0);
    this.numSegments = 0;
    this.triangles = new Float32Array(0);      // x, y of three corners each
    this.triangleCell = new Int32Array(0);
    this.numTriangles = 0;
  }

  get numCells() { return this.c ? this.c.cellId.length : 0; }
  get numJunctions() { return this.c ? this.c.junctionId.length : 0; }

  update(frame) {
    if (frame.connectivity) {
      this.c = frame.connectivity;
      this.placeOfCell = new Map([...this.c.cellId].map((id, k) => [id, k]));
      this.placeOfJunction = new Map([...this.c.junctionId].map((id, k) => [id, k]));
    }
    this.positions = frame.positions;
    this.centres = frame.centres;
    this.box = frame.status.periodic ? [frame.status.lx, frame.status.ly] : [0, 0];
    this.#placeCells();
    this.#placeJunctions();
    this.#triangulate();
  }

  #placeCells() {
    const { cellStart, cellVertices } = this.c;
    const [lx, ly] = this.box;
    const r = this.positions;
    if (this.corners.length < 2 * cellVertices.length) this.corners = new Float32Array(3 * cellVertices.length);
    for (let k = 0; k < this.numCells; k++) {
      const cx = this.centres[2 * k], cy = this.centres[2 * k + 1];
      let x = 0, y = 0;
      for (let i = cellStart[k]; i < cellStart[k + 1]; i++) {
        const v = cellVertices[i];
        const fromX = i === cellStart[k] ? cx : x, fromY = i === cellStart[k] ? cy : y;
        x = fromX + nearest(r[2 * v] - fromX, lx);
        y = fromY + nearest(r[2 * v + 1] - fromY, ly);
        this.corners[2 * i] = x;
        this.corners[2 * i + 1] = y;
      }
    }
  }

  #placeJunctions() {
    const { junctionVertices, junctionCells } = this.c;
    const [lx, ly] = this.box;
    const r = this.positions, n = this.numJunctions;
    if (this.segmentJunction.length < 2 * n) {
      this.segments = new Float32Array(4 * 3 * n);
      this.segmentJunction = new Int32Array(3 * n);
    }
    let m = 0;
    for (let j = 0; j < n; j++) {
      const a = junctionVertices[2 * j], b = junctionVertices[2 * j + 1];
      const dx = nearest(r[2 * b] - r[2 * a], lx), dy = nearest(r[2 * b + 1] - r[2 * a + 1], ly);
      let lastX = NaN, lastY = NaN;
      for (let side = 0; side < 2; side++) {
        const k = junctionCells[2 * j + side];
        if (k < 0) continue;
        const mx = r[2 * a] + dx / 2, my = r[2 * a + 1] + dy / 2;
        const x = this.centres[2 * k] + nearest(mx - this.centres[2 * k], lx);
        const y = this.centres[2 * k + 1] + nearest(my - this.centres[2 * k + 1], ly);
        if (Math.abs(x - lastX) + Math.abs(y - lastY) < 1e-3) continue;
        this.segments.set([x - dx / 2, y - dy / 2, x + dx / 2, y + dy / 2], 4 * m);
        this.segmentJunction[m++] = j;
        lastX = x;
        lastY = y;
      }
    }
    this.numSegments = m;
  }

  #triangulate() {
    const { cellStart, cellVertices } = this.c;
    if (this.triangleCell.length < cellVertices.length) {
      this.triangleCell = new Int32Array(2 * cellVertices.length);
      this.triangles = new Float32Array(6 * 2 * cellVertices.length);
    }
    const p = this.corners, out = this.triangles;
    let t = 0;
    for (let k = 0; k < this.numCells; k++) {
      const first = cellStart[k], last = cellStart[k + 1], x = p[2 * first], y = p[2 * first + 1];
      let cx = 0, cy = 0;
      for (let i = first; i < last; i++) {
        cx += p[2 * i] - x;
        cy += p[2 * i + 1] - y;
      }
      cx = x + cx / (last - first);
      cy = y + cy / (last - first);
      const before = t;
      let fits = true;
      for (let i = first; i < last && fits; i++) {
        const j = i + 1 < last ? i + 1 : first;
        const ax = p[2 * i], ay = p[2 * i + 1], bx = p[2 * j], by = p[2 * j + 1];
        fits = (ax - cx) * (by - cy) - (ay - cy) * (bx - cx) >= 0;
        out.set([cx, cy, ax, ay, bx, by], 6 * t);
        this.triangleCell[t++] = k;
      }
      if (fits) continue;
      t = before;                                  // not star-shaped, as a large wound can be: cut off ears
      for (const [a, b, c] of cutEars(p, first, last)) {
        out.set([p[2 * a], p[2 * a + 1], p[2 * b], p[2 * b + 1], p[2 * c], p[2 * c + 1]], 6 * t);
        this.triangleCell[t++] = k;
      }
    }
    this.numTriangles = t;
  }

  /** Corners of a cell as [x, y] pairs. */
  polygon(k) {
    const points = [];
    for (let i = this.c.cellStart[k]; i < this.c.cellStart[k + 1]; i++) points.push([this.corners[2 * i], this.corners[2 * i + 1]]);
    return points;
  }

  /** Ends of a junction: [x1, y1, x2, y2]. */
  segment(j) {
    const m = this.segmentJunction.subarray(0, this.numSegments).indexOf(j);
    return m < 0 ? null : [...this.segments.subarray(4 * m, 4 * m + 4)];
  }

  /** Place of the cell or wound under a point, or -1. */
  cellAt(x, y) {
    const [lx, ly] = this.box;
    for (let k = 0; k < this.numCells; k++) {
      const px = this.centres[2 * k] + nearest(x - this.centres[2 * k], lx);
      const py = this.centres[2 * k + 1] + nearest(y - this.centres[2 * k + 1], ly);
      if (this.#contains(k, px, py)) return k;
    }
    return -1;
  }

  #contains(k, x, y) {
    const { cellStart } = this.c, p = this.corners;
    let inside = false;
    for (let i = cellStart[k], j = cellStart[k + 1] - 1; i < cellStart[k + 1]; j = i++) {
      const yi = p[2 * i + 1], yj = p[2 * j + 1];
      if (yi > y !== yj > y && x < ((p[2 * j] - p[2 * i]) * (y - yi)) / (yj - yi) + p[2 * i]) inside = !inside;
    }
    return inside;
  }

  /** Place of the junction closest to a point, if it is within reach, or -1. */
  junctionAt(x, y, reach) {
    const [lx, ly] = this.box, s = this.segments;
    let best = -1, closest = reach;
    for (let m = 0; m < this.numSegments; m++) {
      const dx = s[4 * m + 2] - s[4 * m], dy = s[4 * m + 3] - s[4 * m + 1];
      const mx = s[4 * m] + dx / 2, my = s[4 * m + 1] + dy / 2;
      const px = nearest(x - mx, lx), py = nearest(y - my, ly);
      const l2 = dx * dx + dy * dy;
      const u = l2 > 0 ? Math.max(-0.5, Math.min(0.5, (px * dx + py * dy) / l2)) : 0;
      const d = Math.hypot(px - u * dx, py - u * dy);
      if (d < closest) {
        closest = d;
        best = this.segmentJunction[m];
      }
    }
    return best;
  }

  /** Places of the cells and wounds on a line, with the middle of the part of the line inside each and its length. */
  cellsAlong(x1, y1, x2, y2, spacing) {
    const length = Math.hypot(x2 - x1, y2 - y1), n = Math.max(1, Math.ceil(length / spacing)), found = new Map();
    for (let i = 0; i <= n; i++) {
      const x = x1 + ((x2 - x1) * i) / n, y = y1 + ((y2 - y1) * i) / n, k = this.cellAt(x, y);
      if (k < 0) continue;
      const part = found.get(k) ?? { k, x: 0, y: 0, points: 0 };
      part.x += x;
      part.y += y;
      part.points++;
      found.set(k, part);
    }
    return [...found.values()].map(({ k, x, y, points }) => ({ k, x: x / points, y: y / points, length: (points * length) / n }));
  }

  /** Places of the cells whose centres lie inside a closed curve, given as [x, y] pairs. */
  cellsInside(curve) {
    const [lx, ly] = this.box, found = [];
    const inside = (x, y) => {
      let odd = false;
      for (let i = 0, j = curve.length - 1; i < curve.length; j = i++) {
        const [xi, yi] = curve[i], [xj, yj] = curve[j];
        if (yi > y !== yj > y && x < ((xj - xi) * (y - yi)) / (yj - yi) + xi) odd = !odd;
      }
      return odd;
    };
    const shifts = (l) => (l > 0 ? [-2 * l, -l, 0, l, 2 * l] : [0]);
    for (let k = 0; k < this.numCells; k++) {
      if (this.c.cellKind[k] !== 0) continue;
      const x = this.centres[2 * k], y = this.centres[2 * k + 1];
      if (shifts(lx).some((sx) => shifts(ly).some((sy) => inside(x + sx, y + sy)))) found.push(k);
    }
    return found;
  }

  /** Place of the junction at the edge of an open tissue that is closest to a point, or -1. */
  edgeJunctionAt(x, y, reach) {
    let best = -1, closest = reach;
    for (let m = 0; m < this.numSegments; m++) {
      const j = this.segmentJunction[m];
      if (this.c.junctionCells[2 * j] >= 0 && this.c.junctionCells[2 * j + 1] >= 0) continue;
      const s = this.segments.subarray(4 * m, 4 * m + 4), dx = s[2] - s[0], dy = s[3] - s[1], l2 = dx * dx + dy * dy;
      const u = l2 > 0 ? Math.max(0, Math.min(1, ((x - s[0]) * dx + (y - s[1]) * dy) / l2)) : 0;
      const d = Math.hypot(x - s[0] - u * dx, y - s[1] - u * dy);
      if (d < closest) [closest, best] = [d, j];
    }
    return best;
  }

  /** The line along which a cell divides, across its long axis: [x1, y1, x2, y2]. The engine works it out again for itself. */
  divisionLine(k) {
    const p = this.polygon(k), n = p.length;
    let area2 = 0, cx = 0, cy = 0, xx = 0, yy = 0, xy = 0;
    const [ox, oy] = p[0], q = p.map(([x, y]) => [x - ox, y - oy]);
    q.forEach(([ax, ay], i) => {
      const [bx, by] = q[(i + 1) % n], c = ax * by - ay * bx;
      area2 += c;
      cx += c * (ax + bx);
      cy += c * (ay + by);
    });
    cx /= 3 * area2;
    cy /= 3 * area2;
    const r = q.map(([x, y]) => [x - cx, y - cy]);
    r.forEach(([ax, ay], i) => {
      const [bx, by] = r[(i + 1) % n], c = ax * by - ay * bx;
      xx += c * (ax * ax + ax * bx + bx * bx);
      yy += c * (ay * ay + ay * by + by * by);
      xy += (c * (2 * ax * ay + ax * by + bx * ay + 2 * bx * by)) / 2;
    });
    const angle = Math.atan2(2 * xy, xx - yy) / 2, dx = -Math.sin(angle), dy = Math.cos(angle);
    let before = -Infinity, after = Infinity;
    r.forEach(([ax, ay], i) => {
      const [bx, by] = r[(i + 1) % n], o1 = dx * ay - dy * ax, o2 = dx * by - dy * bx;
      if (o1 > 0 === o2 > 0) return;
      const s = o1 / (o1 - o2), t = dx * (ax + s * (bx - ax)) + dy * (ay + s * (by - ay));
      if (t > 0) after = Math.min(after, t);
      else before = Math.max(before, t);
    });
    const x = ox + cx, y = oy + cy;
    return [x + before * dx, y + before * dy, x + after * dx, y + after * dy];
  }

  /** Smallest rectangle around the tissue: the box if it is periodic. */
  bounds() {
    const [lx, ly] = this.box;
    if (lx > 0) return [-lx / 2, -ly / 2, lx / 2, ly / 2];
    const b = [Infinity, Infinity, -Infinity, -Infinity];
    const n = this.c.cellVertices.length;
    for (let i = 0; i < n; i++) {
      b[0] = Math.min(b[0], this.corners[2 * i]);
      b[1] = Math.min(b[1], this.corners[2 * i + 1]);
      b[2] = Math.max(b[2], this.corners[2 * i]);
      b[3] = Math.max(b[3], this.corners[2 * i + 1]);
    }
    return b;
  }
}

/** Triangles of a simple counter-clockwise polygon, as triples of indices into p. */
export function cutEars(p, first, last) {
  const ring = [];
  for (let i = first; i < last; i++) ring.push(i);
  const turn = (a, b, c) => (p[2 * b] - p[2 * a]) * (p[2 * c + 1] - p[2 * a + 1]) - (p[2 * b + 1] - p[2 * a + 1]) * (p[2 * c] - p[2 * a]);
  const triangles = [];
  while (ring.length > 3) {
    let ear = -1;
    for (let i = 0; i < ring.length && ear < 0; i++) {
      const a = ring[(i + ring.length - 1) % ring.length], b = ring[i], c = ring[(i + 1) % ring.length];
      if (turn(a, b, c) <= 0) continue;
      const free = ring.every((q) => q === a || q === b || q === c || turn(a, b, q) < 0 || turn(b, c, q) < 0 || turn(c, a, q) < 0);
      if (free) ear = i;
    }
    if (ear < 0) ear = 0;                          // the polygon crosses itself for the moment; any triangle will do
    const n = ring.length;
    triangles.push([ring[(ear + n - 1) % n], ring[ear], ring[(ear + 1) % n]]);
    ring.splice(ear, 1);
  }
  triangles.push(ring);
  return triangles;
}
