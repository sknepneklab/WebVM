// Which part of the plane is on screen. Lengths on screen are in CSS pixels, and y points up in the tissue.

export class Camera {
  constructor() {
    this.x = 0;
    this.y = 0;
    this.scale = 20;              // pixels per unit length
    this.fitted = 20;             // the scale at which everything fits, shown as 100%
    this.width = 1;
    this.height = 1;
    this.following = true;        // keep everything in view until the user moves the picture
  }

  resize(width, height) {
    this.width = Math.max(1, width);
    this.height = Math.max(1, height);
  }

  /** Show a rectangle. covered is the width of what lies on the picture at the right. It is left free if that does not cost too much size. */
  fit([x0, y0, x1, y1], margin = 0.06, covered = 0) {
    const room = 1 - 2 * margin, tall = (this.height * room) / Math.max(1e-9, y1 - y0);
    const scaleIn = (width) => Math.min((width * room) / Math.max(1e-9, x1 - x0), tall);
    const beside = scaleIn(this.width - covered), whole = scaleIn(this.width), aside = covered > 0 && beside > 0.75 * whole;
    this.fitted = aside ? beside : whole;
    this.scale = this.fitted;
    this.x = (x0 + x1) / 2 + (aside ? covered / 2 / this.scale : 0);
    this.y = (y0 + y1) / 2;
  }

  /** Look closely at a part of the tissue. The scale that counts as 100% stays the same. */
  focus(bounds) {
    const { fitted } = this;
    this.fit(bounds, 0.02);
    this.fitted = fitted;
    this.following = false;
  }

  toScreen(x, y) {
    return [this.width / 2 + (x - this.x) * this.scale, this.height / 2 - (y - this.y) * this.scale];
  }

  toWorld(sx, sy) {
    return [this.x + (sx - this.width / 2) / this.scale, this.y - (sy - this.height / 2) / this.scale];
  }

  pan(dx, dy) {
    this.x -= dx / this.scale;
    this.y += dy / this.scale;
    this.following = false;
  }

  zoomAt(sx, sy, factor) {
    const [x, y] = this.toWorld(sx, sy);
    this.scale = Math.min(200 * this.fitted, Math.max(0.1 * this.fitted, this.scale * factor));
    const [x2, y2] = this.toWorld(sx, sy);
    this.x += x - x2;
    this.y += y - y2;
    this.following = false;
  }
}
