// Records how a sheared tissue answers: the stress against the strain, and the
// moduli G' and G'' against the frequency. It can also go through a range of
// frequencies by itself.
//
// If the strain is gamma sin(wt), the stress is gamma [G' sin(wt) + G'' cos(wt)].
// The engine works both out once per cycle; see engine/src/shear.cpp.

import { shearMode } from '../scene.js';

const MOST = 4000;                                  // points of a curve kept; beyond that every second one is dropped
const YIELDED = 2;                                  // from this strain on the tissue flows and has forgotten how it started
const SWEEP = Array.from({ length: 13 }, (_, i) => 0.02 * 10 ** (i / 4));          // angular frequencies
const FAST = 500;                                   // steps per frame during a sweep
const STEADY = 5e-4, GOOD = 0.01, LONGEST = 400;    // change between two cycles, and most cycles for one frequency

/** What the moduli depend on. */
const conditions = ({ tissue, mechanics, activity, dynamics: { friction, noise }, wet, shear: { amplitude } }) =>
  JSON.stringify([tissue, mechanics, activity.v0, activity.zeta, friction, noise, wet, amplitude]);

/** What a curve of stress against strain depends on. */
const settings = ({ mechanics, activity, dynamics: { friction, noise }, wet, shear: { mode, rate } }) =>
  JSON.stringify([mechanics, activity, friction, noise, wet, mode, rate]);

export class ShearExperiment {
  constructor(app) {
    this.app = app;
    this.forget();
    app.on('tissue', () => {
      this.stopSweep();
      this.#newRun();
    });
    app.on('frame', (frame) => this.#follow(frame));
  }

  /** Throw everything away, for another example. */
  forget() {
    this.stopSweep();
    this.pastCurves = [];
    this.curve = { x: [], y: [], name: '', settings: '' };
    this.pastModuli = null;
    this.#clearModuli();
  }

  #clearModuli() {
    this.moduli = { points: [], name: '', conditions: '' };
  }

  // ------------------------------------------------- stress against strain

  /** A new tissue starts a new curve, and so do new settings. The last few stay for comparison. */
  #newRun() {
    const { curve } = this;
    if (curve.x.length > 10) this.pastCurves = [...this.pastCurves.filter((c) => c.name !== curve.name), curve].slice(-3);
    this.curve = { x: [], y: [], name: this.app.runName(), settings: settings(this.app.scene) };
  }

  #follow({ status: { sheared }, running }) {
    const mode = shearMode(this.app.scene);
    if (mode === 'oscillating') return this.#listen(sheared, running);
    if (mode === 'none' || !sheared.ready) return;
    if (this.curve.settings !== settings(this.app.scene)) this.#newRun();
    const { curve } = this;
    if (curve.x.at(-1) === sheared.strain) return;
    curve.x.push(sheared.strain);
    curve.y.push(sheared.stress);
    if (curve.x.length > MOST) for (const key of ['x', 'y']) curve[key] = curve[key].filter((_, i) => i % 2 === 0);
  }

  /** Mean stress once the tissue flows: { mean, from, to }, or null if it does not yet. */
  yieldStress() {
    const { x, y } = this.curve, first = x.findIndex((strain) => Math.abs(strain) >= YIELDED);
    if (first < 0 || x.length - first < 10) return null;
    const flowing = y.slice(first);
    return { mean: flowing.reduce((a, b) => a + b, 0) / flowing.length, from: x[first], to: x.at(-1) };
  }

  /** The lines of the graph. In oscillating shear they are the loops of the last cycle and the present one. */
  curves() {
    const { app } = this;
    if (shearMode(app.scene) !== 'oscillating') return [...this.pastCurves.map((c) => ({ ...c, past: true })), this.curve];
    const loop = (values = []) => ({ x: [...values].filter((_, i) => i % 2 === 0), y: [...values].filter((_, i) => i % 2) });
    const { last, now } = app.frame?.loop ?? {};
    return last?.length ? [{ ...loop(now), past: true }, loop(last)] : [loop(now)];
  }

  // --------------------------------------------------------------- moduli

  /** Start a new set of points if the tissue is no longer the same. The last one stays for comparison. */
  #sort() {
    const { app } = this, now = conditions(app.scene);
    if (now === this.moduli.conditions) return;
    if (this.moduli.points.length > 2) this.pastModuli = this.moduli;
    this.moduli = { points: [], name: app.runName(), conditions: now };
    this.old = true;                                // frames on their way may still be about the tissue before
  }

  #listen({ cycle, change, storage, loss, period }, running) {
    const { app } = this;
    this.#sort();
    if (cycle < 2) this.old = false;
    if (this.old) return;
    const expected = !this.sweeping || Math.abs(period - this.sweeping.period) < 1e-9 * period;        // new settings take a moment to arrive
    const steady = cycle >= 3 && change < (this.sweeping ? STEADY : GOOD);
    if (expected && (steady || (this.sweeping && cycle >= LONGEST))) {
      const omega = (2 * Math.PI) / period, points = this.moduli.points.filter((p) => Math.abs(Math.log(p.omega / omega)) > 1e-3);
      this.moduli.points = [...points, { omega, storage, loss }].sort((a, b) => a.omega - b.omega);
      if (this.sweeping) this.#next();
    }
    if (this.sweeping && !running && !app.running) this.stopSweep();
  }

  /** Measure at one frequency after the other, the fast ones first. */
  async sweep() {
    const { app } = this, { shear, dynamics } = app.scene;
    if (this.sweeping) return;
    if (shearMode(app.scene) !== 'oscillating') throw new Error('Choose shear to and fro first.');
    this.#sort();
    this.moduli.points = [];
    this.sweeping = { left: [...SWEEP], before: [shear.period, dynamics.stepsPerFrame] };
    app.change('dynamics', 'stepsPerFrame', FAST);
    this.#next();
    app.emit('sweep');
    await app.run();
  }

  #next() {
    const { app, sweeping } = this, omega = sweeping.left.pop();
    if (omega === undefined) {
      this.stopSweep();
      app.pause();
      return;
    }
    sweeping.period = +((2 * Math.PI) / omega).toPrecision(6);
    app.change('shear', 'period', sweeping.period);
    app.caption(`Frequency ${SWEEP.length - sweeping.left.length} of ${SWEEP.length}`, `One cycle takes a time of ${sweeping.period.toPrecision(3)}. The next frequency follows once the response no longer changes from cycle to cycle.`);
  }

  stopSweep() {
    if (!this.sweeping) return;
    const { app, sweeping: { before: [period, stepsPerFrame] } } = this;
    this.sweeping = null;
    app.change('shear', 'period', period);
    app.change('dynamics', 'stepsPerFrame', stepsPerFrame);
    app.caption(null);
    app.emit('sweep');
  }

  /**
   * What theory says for a honeycomb whose cells pull on their junctions: { low, high, time, viscosity }, or null for
   * everything else. Under a uniform shear the only thing that can relax is the shift between the two kinds of
   * vertices, those with a junction pointing up and those with one pointing down.
   */
  theory() {
    const { app } = this, { tissue, mechanics: { A0, p0, kP }, activity, dynamics, wet } = app.scene, s = app.frame?.status;
    if (!s || tissue.lattice !== 'hexagonal' || s.lastingFlips || activity.v0 || activity.zeta || s.wounds) return null;
    if (wet.enabled && (wet.side > 0 || wet.shape > 0 || !(wet.surface > 0))) return null;
    const area = s.meanArea, side = Math.sqrt((2 * area) / (3 * Math.sqrt(3))), perimeter = 6 * side, pull = 2 * kP * (perimeter - p0 * Math.sqrt(A0));
    if (!(pull > 0)) return null;                    // the honeycomb is not stable then
    return {
      low: (pull * perimeter) / (4 * area), high: (3 * pull * perimeter) / (8 * area),
      time: ((wet.enabled ? wet.surface : dynamics.friction) * side) / (6 * pull),
      viscosity: wet.enabled ? (wet.contact * Math.sqrt(3)) / 2 : 0,
    };
  }

  /** Points and lines for the graph of the moduli. */
  spectrum() {
    const { moduli, pastModuli } = this, xs = moduli.points.map((p) => p.omega), theory = this.theory(), series = [];
    if (pastModuli)
      for (const key of ['storage', 'loss'])
        series.push({ x: pastModuli.points.map((p) => p.omega), y: pastModuli.points.map((p) => p[key]), past: true, dots: true, name: key === 'storage' ? pastModuli.name : '' });
    if (theory) {
      const low = Math.min(SWEEP[0], ...xs), high = Math.max(SWEEP.at(-1), ...xs);
      const x = Array.from({ length: 81 }, (_, i) => low * (high / low) ** (i / 80)), { low: G0, high: G1, time, viscosity } = theory;
      const part = (w) => (w * time) ** 2 / (1 + (w * time) ** 2);
      series.push({ x, y: x.map((w) => G0 + (G1 - G0) * part(w)), tone: 0, thin: true });
      series.push({ x, y: x.map((w) => ((G1 - G0) * part(w)) / (w * time) + w * viscosity), tone: 1, thin: true });
    }
    series.push({ x: xs, y: moduli.points.map((p) => p.loss), tone: 1, dots: true, label: 'loss G″' });
    series.push({ x: xs, y: moduli.points.map((p) => p.storage), tone: 0, dots: true, label: 'storage G′' });
    return series;
  }
}
