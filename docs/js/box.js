// The periodic box. The copies above and below it can be shifted along x, if the tissue is sheared.
// See engine/src/box.hpp.

export class Box {
  /** From the status of the engine. Without one, or for an open tissue, nothing is periodic. */
  constructor({ periodic = false, lx = 0, ly = 0, tilt = 0, strain = 0 } = {}) {
    Object.assign(this, { periodic, lx, ly, tilt, strain });
  }

  /**
   * The copy of a point that lies in the box. For a displacement it is the shortest copy, as long as that is
   * shorter than half the box. The page only asks for displacements within a cell or between two frames.
   */
  fold(x, y) {
    if (!this.periodic) return [x, y];
    const row = Math.round(y / this.ly), along = x - row * this.tilt;
    return [along - this.lx * Math.round(along / this.lx), y - row * this.ly];
  }

  /** The copy of a point that is closest to another one. */
  near(x, y, toX, toY) {
    const [dx, dy] = this.fold(x - toX, y - toY);
    return [toX + dx, toY + dy];
  }

  /** Are two points of a path so far apart that it has left the box in between? */
  jumps(x1, y1, x2, y2) {
    return this.periodic && (Math.abs(x2 - x1) > this.lx / 2 || Math.abs(y2 - y1) > this.ly / 2);
  }

  /** Shift of a copy: column i, row j. */
  shift(i, j) { return [i * this.lx + j * this.tilt, j * this.ly]; }
}
