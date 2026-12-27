// Line graphs and bar charts on a canvas, just enough for this page.
//
// One axis per graph and one measure per axis. Colours come from the style
// sheet, so both follow the light and dark themes.

import { PS } from '../order.js';
import { format, h } from './dom.js';

const MARGIN = { left: 58, right: 14, top: 10, bottom: 34 };
const REST = 1.5, DATA = 2;

function niceTicks(low, high, about) {
  const raw = (high - low) / Math.max(1, about), power = 10 ** Math.floor(Math.log10(raw));
  const step = [1, 2, 5, 10].map((m) => m * power).find((s) => s >= raw * 0.999);
  const ticks = [];
  for (let v = Math.ceil(low / step - 1e-9) * step; v <= high + 1e-9 * step; v += step) ticks.push(Math.abs(v) < 1e-9 * step ? 0 : v);
  return ticks;
}

/** Powers of ten, and if the axis is too short for two of them also their multiples by 2 and 5. */
function logTicks(low, high) {
  const ticks = (steps) => {
    const list = [];
    for (let e = Math.floor(Math.log10(low)); e <= Math.ceil(Math.log10(high)); e++) for (const m of steps) list.push(m * 10 ** e);
    return list.filter((v) => v >= low * (1 - 1e-9) && v <= high * (1 + 1e-9));
  };
  const powers = ticks([1]);
  return powers.length > 1 ? powers : ticks([1, 2, 5]);
}

function tickLabel(value) {
  const size = Math.abs(value);
  if (value !== 0 && (size >= 1e5 || size < 1e-3)) return `10${[...String(Math.round(Math.log10(size)))].map((c) => '⁰¹²³⁴⁵⁶⁷⁸⁹'[c] ?? '⁻').join('')}`;
  return String(+value.toPrecision(3)).replace('-', '−');
}

class Plot {
  constructor(label) {
    this.canvas = h('canvas', { class: 'graph__canvas', tabindex: '0', role: 'img', 'aria-label': label });
    this.tip = h('div', { class: 'graph__tip', hidden: true });
    this.element = h('div', { class: 'graph' }, this.canvas, this.tip);
    this.label = label;
    this.at = null;
    new ResizeObserver(() => this.draw()).observe(this.element);
    this.canvas.addEventListener('pointermove', (event) => {
      const rect = this.canvas.getBoundingClientRect();
      this.point(event.clientX - rect.left, event.clientY - rect.top);
    });
    this.canvas.addEventListener('pointerleave', () => this.point(null));
    this.canvas.addEventListener('blur', () => this.point(null));
    this.canvas.addEventListener('keydown', (event) => {
      const move = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
      if (!move) return;
      event.preventDefault();
      this.nudge(move);
    });
  }

  point(x, y = null) {
    this.at = x;
    this.atY = y;
    this.draw();
  }

  begin() {
    const { width, height } = this.element.getBoundingClientRect();
    if (width < 40 || height < 40) return null;
    const ratio = window.devicePixelRatio || 1;
    if (this.canvas.width !== Math.round(width * ratio) || this.canvas.height !== Math.round(height * ratio)) {
      this.canvas.width = Math.round(width * ratio);
      this.canvas.height = Math.round(height * ratio);
    }
    const css = getComputedStyle(this.element), token = (name) => css.getPropertyValue(name).trim();
    this.colour = {
      text: token('--fg-2'), faint: token('--fg-3'), grid: token('--border-faint'), axis: token('--border-strong'),
      tones: [1, 2, 3].map((i) => token(`--chart-${i}`)).concat(PS.map((p) => token(`--order-${p}`))), now: token('--chart-1'), other: token('--chart-2'), past: token('--fg-mute'), surface: token('--surface'),
    };
    this.font = token('--font-sans');
    const ink = this.canvas.getContext('2d');
    ink.setTransform(ratio, 0, 0, ratio, 0, 0);
    ink.clearRect(0, 0, width, height);
    ink.font = `11px ${this.font}`;
    ink.lineJoin = ink.lineCap = 'round';
    this.width = width;
    this.height = height;
    return ink;
  }

  frame(ink, xTicks, yTicks, X, Y, xLabel, yLabel) {
    const right = this.width - MARGIN.right, bottom = this.height - MARGIN.bottom;
    ink.lineWidth = 1;
    ink.textBaseline = 'middle';
    ink.textAlign = 'right';
    for (const v of yTicks) {
      const y = Math.round(Y(v)) + 0.5;
      ink.strokeStyle = this.colour.grid;
      ink.beginPath();
      ink.moveTo(MARGIN.left, y);
      ink.lineTo(right, y);
      ink.stroke();
      ink.fillStyle = this.colour.text;
      ink.fillText(tickLabel(v), MARGIN.left - 6, y);
    }
    ink.strokeStyle = this.colour.axis;
    ink.beginPath();
    ink.moveTo(MARGIN.left, bottom + 0.5);
    ink.lineTo(right, bottom + 0.5);
    ink.stroke();
    ink.textAlign = 'center';
    ink.textBaseline = 'top';
    ink.fillStyle = this.colour.text;
    for (const v of xTicks) ink.fillText(tickLabel(v), X(v), bottom + 5);
    ink.fillStyle = this.colour.faint;
    ink.fillText(xLabel, (MARGIN.left + right) / 2, bottom + 19);
    if (yLabel) {
      ink.save();
      ink.translate(9, (MARGIN.top + bottom) / 2);
      ink.rotate(-Math.PI / 2);
      ink.textBaseline = 'middle';
      ink.fillText(yLabel, 0, 0);
      ink.restore();
    }
  }

  /** A point with a rim in the colour of the paper. */
  dot(ink, x, y, colour) {
    for (const [radius, fill] of [[6, this.colour.surface], [4, colour]]) {
      ink.fillStyle = fill;
      ink.beginPath();
      ink.arc(x, y, radius, 0, 7);
      ink.fill();
    }
  }

  /** Text inside the plot, with a rim in the colour of the paper so that it can be read across a line. */
  note(ink, text, x, y, colour) {
    ink.strokeStyle = this.colour.surface;
    ink.lineWidth = 4;
    ink.strokeText(text, x, y);
    ink.fillStyle = colour;
    ink.fillText(text, x, y);
  }

  showTip(x, y, rows) {
    this.tip.replaceChildren(...rows.map(([value, name]) => h('div', {}, h('strong', {}, value), ` ${name}`)));
    this.tip.hidden = false;
    const w = this.tip.offsetWidth;
    this.tip.style.left = `${Math.max(0, Math.min(this.width - w, x + 12 + w > this.width ? x - w - 12 : x + 12))}px`;
    this.tip.style.top = `${Math.max(0, y)}px`;
  }

  empty(ink, text) {
    this.tip.hidden = true;
    ink.fillStyle = this.colour.faint;
    ink.textAlign = 'center';
    ink.textBaseline = 'middle';
    ink.fillText(text, this.width / 2, this.height / 2);
  }
}

/**
 * series: [{ x, y, name, past, tone, dashed, thin, dots, cloud, label }]. dots draws points and no line, and cloud does
 * so for many points without order. The pointer reads the last one that is not past, or all that have a label if there
 * are any, or in a cloud the nearest point. tone is the place of the colour, from 0: three general ones, then one for
 * each p of the order of cell shapes. Series with labels need a key next to the graph.
 * options: xLabel, yLabel, xName, yName, log (both axes, or 'y' for this one only), reference: { value, name }, mark: { x, name }, least (smallest height of the axis),
 * ends: { x: [0, 1], y: [0, 1] } for axes that do not follow the data
 */
export class LineGraph extends Plot {
  constructor(label, options) {
    super(label);
    this.options = options;
    this.series = [];
  }

  set(series, options = {}) {
    this.series = series;
    Object.assign(this.options, options);
    this.draw();
  }

  nudge(move) {
    const s = this.series.findLast((item) => !item.past);
    if (!s?.x.length || !this.X) return;
    this.index = Math.max(0, Math.min(s.x.length - 1, (this.index ?? s.x.length - 1) + move * Math.max(1, Math.round(s.x.length / 60))));
    this.point(this.X(s.x[this.index]), this.Y(s.y[this.index]));
  }

  draw() {
    const ink = this.begin();
    if (!ink) return;
    const { log, reference, mark, ends: fixed, xLabel, yLabel, xName, yName } = this.options;
    const logX = log === true, logY = !!log;
    const usable = (v, onLog = logY) => Number.isFinite(v) && (!onLog || v > 0), known = (s, i) => usable(s.x[i], logX) && usable(s.y[i]);
    let x0 = Infinity, x1 = -Infinity, y0 = Infinity, y1 = -Infinity;
    for (const s of this.series)
      for (let i = 0; i < s.x.length; i++) {
        if (!known(s, i)) continue;
        x0 = Math.min(x0, s.x[i]);
        x1 = Math.max(x1, s.x[i]);
        y0 = Math.min(y0, s.y[i]);
        y1 = Math.max(y1, s.y[i]);
      }
    if (fixed?.x && x1 >= x0) [x0, x1] = fixed.x;
    if (!(x1 > x0)) return this.empty(ink, this.options.wait ?? 'Press Run to record');
    if (reference) [y0, y1] = [Math.min(y0, reference.value), Math.max(y1, reference.value)];
    const right = this.width - MARGIN.right, bottom = this.height - MARGIN.bottom;
    const plain = (v) => v, fx = logX ? Math.log10 : plain, fy = logY ? Math.log10 : plain;
    if (logY) {
      y0 = 10 ** Math.floor(Math.log10(y0) + 1e-9);
      y1 = 10 ** Math.ceil(Math.log10(y1) - 1e-9);
      if (y1 <= y0) y1 = 10 * y0;
    } else if (fixed?.y) {
      [y0, y1] = fixed.y;
    } else {
      const least = Math.max(this.options.least ?? 0, 1e-12, 1e-6 * Math.max(Math.abs(y0), Math.abs(y1)));
      if (y1 - y0 < least) [y0, y1] = [(y0 + y1 - least) / 2, (y0 + y1 + least) / 2];
      const pad = 0.06 * (y1 - y0);
      [y0, y1] = [y0 >= 0 && y0 - pad < 0 ? 0 : y0 - pad, y1 + pad];
    }
    const X = (this.X = (v) => MARGIN.left + ((fx(v) - fx(x0)) / (fx(x1) - fx(x0))) * (right - MARGIN.left));
    const Y = (this.Y = (v) => bottom - ((fy(v) - fy(y0)) / (fy(y1) - fy(y0))) * (bottom - MARGIN.top));
    const xTicks = logX ? logTicks(x0, x1) : niceTicks(x0, x1, (right - MARGIN.left) / 60);
    this.frame(ink, xTicks, logY ? logTicks(y0, y1) : niceTicks(y0, y1, (bottom - MARGIN.top) / 34), X, Y, xLabel, yLabel);

    if (mark && mark.x > x0 && mark.x < x1) {
      ink.strokeStyle = this.colour.axis;
      ink.beginPath();
      ink.moveTo(X(mark.x), MARGIN.top);
      ink.lineTo(X(mark.x), bottom);
      ink.stroke();
    }
    if (reference) {
      const y = Y(reference.value);
      ink.strokeStyle = this.colour.text;
      ink.lineWidth = REST;
      ink.setLineDash([6, 4]);
      ink.beginPath();
      ink.moveTo(MARGIN.left, y);
      ink.lineTo(right, y);
      ink.stroke();
      ink.setLineDash([]);
    }
    const ends = [];
    for (const s of this.series) {
      ink.strokeStyle = s.past ? this.colour.past : this.colour.tones[s.tone ?? 0];
      ink.lineWidth = s.past || s.thin ? REST : DATA;
      ink.setLineDash(s.dashed ? [6, 4] : []);
      ink.beginPath();
      let drawing = false, last = -1;
      if (s.cloud) {
        this.cloud(ink, s, X, Y);
        continue;
      }
      if (s.dots) {
        for (let i = 0; i < s.x.length; i++) {
          if (!known(s, i)) continue;
          this.dot(ink, X(s.x[i]), Y(s.y[i]), ink.strokeStyle);
          last = i;
        }
        if (s.name && last >= 0) ends.push({ s, x: X(s.x[last]), y: Y(s.y[last]) - 4 });
        continue;
      }
      for (let i = 0; i < s.x.length; i++) {
        if (!known(s, i)) {
          drawing = false;
          continue;
        }
        ink[drawing ? 'lineTo' : 'moveTo'](X(s.x[i]), Y(s.y[i]));
        drawing = true;
        last = i;
      }
      ink.stroke();
      ink.setLineDash([]);
      if (s.name && last >= 0) ends.push({ s, x: X(s.x[last]), y: Y(s.y[last]) });
    }
    // Words go on top of all lines.
    ink.textAlign = 'left';
    if (mark && mark.x > x0 && mark.x < x1) {
      ink.textBaseline = 'bottom';
      this.note(ink, mark.name, X(mark.x) + 4, bottom - 3, this.colour.faint);
    }
    if (reference) {
      const y = Y(reference.value), above = y - MARGIN.top > 18;
      ink.textBaseline = above ? 'bottom' : 'top';
      this.note(ink, reference.name, MARGIN.left + 4, y + (above ? -3 : 3), this.colour.text);
    }
    // Names at the ends of the lines. Where two would overlap, the older run gives way.
    const placed = [];
    ink.textAlign = 'right';
    ink.textBaseline = 'bottom';
    for (const { s, x, y } of ends.sort((a, b) => !!a.s.past - !!b.s.past)) {
      const wide = ink.measureText(s.name).width, to = Math.max(MARGIN.left + 4 + wide, Math.min(right, x + 2));
      const place = { from: to - wide, to, y: Math.max(MARGIN.top + 12, y - 4) };
      if (placed.some((p) => Math.abs(p.y - place.y) < 13 && p.from < place.to + 6 && place.from < p.to + 6)) continue;
      placed.push(place);
      this.note(ink, s.name, to, place.y, s.past ? this.colour.faint : this.colour.text);
    }

    const s = this.series.findLast((item) => !item.past);
    this.canvas.setAttribute('aria-label', s?.x.length ? `${this.label}. Latest value ${format(s.y.at(-1))} at ${xName} ${format(s.x.at(-1))}.` : this.label);
    if (this.at === null || !s?.x.length) {
      this.tip.hidden = true;
      return;
    }
    if (s.cloud) return this.readCloud(ink, s, X, Y);
    let best = 0;
    for (let i = 1; i < s.x.length; i++) if (usable(s.x[i], logX) && Math.abs(X(s.x[i]) - this.at) < Math.abs(X(s.x[best]) - this.at)) best = i;
    if (!known(s, best)) {
      this.tip.hidden = true;
      return;
    }
    this.index = best;
    const x = X(s.x[best]), y = Y(s.y[best]);
    ink.strokeStyle = this.colour.axis;
    ink.lineWidth = 1;
    ink.beginPath();
    ink.moveTo(x, MARGIN.top);
    ink.lineTo(x, bottom);
    ink.stroke();
    const together = this.series.filter((item) => item.label && usable(item.y[best])).sort((a, b) => a.tone - b.tone);
    for (const item of together.length ? together : [s]) {
      this.dot(ink, x, item === s ? y : Y(item.y[best]), this.colour.tones[item.tone ?? 0]);
    }
    this.showTip(x, MARGIN.top, [...(together.length ? together.map((item) => [format(item.y[best]), item.label]) : [[format(s.y[best]), yName]]), [format(s.x[best]), xName]]);
  }

  /** Many small points. They let through, so that one can see where they are dense. */
  cloud(ink, s, X, Y) {
    ink.fillStyle = this.colour.tones[s.tone ?? 0];
    ink.globalAlpha = s.x.length > 1000 ? 0.4 : 0.6;
    ink.beginPath();
    for (let i = 0; i < s.x.length; i++) {
      ink.moveTo(X(s.x[i]) + 2, Y(s.y[i]));
      ink.arc(X(s.x[i]), Y(s.y[i]), 2, 0, 7);
    }
    ink.fill();
    ink.globalAlpha = 1;
  }

  readCloud(ink, s, X, Y) {
    let best = -1, least = 15;
    for (let i = 0; i < s.x.length; i++) {
      const away = Math.hypot(X(s.x[i]) - this.at, Y(s.y[i]) - this.atY);
      if (away < least) [best, least] = [i, away];
    }
    this.tip.hidden = best < 0;
    if (best < 0) return;
    this.index = best;
    const { xName, yName } = this.options;
    this.dot(ink, X(s.x[best]), Y(s.y[best]), this.colour.tones[s.tone ?? 0]);
    this.showTip(X(s.x[best]), MARGIN.top, [[format(s.x[best]), xName], [format(s.y[best]), yName], ...(s.names ? [['', s.names[best]]] : [])]);
  }
}

/** bars: [{ from, to, count, colour, name }]. Used for histograms, so the bars touch but for a small gap. */
export class BarGraph extends Plot {
  constructor(label, options) {
    super(label);
    this.options = options;
    this.bars = [];
  }

  set(bars, options = {}) {
    this.bars = bars;
    Object.assign(this.options, options);
    this.draw();
  }

  nudge(move) {
    if (!this.bars.length || !this.X) return;
    this.index = Math.max(0, Math.min(this.bars.length - 1, (this.index ?? -1) + move));
    const bar = this.bars[this.index];
    this.point(this.X((bar.from + bar.to) / 2));
  }

  draw() {
    const ink = this.begin();
    if (!ink) return;
    const total = this.bars.reduce((sum, bar) => sum + bar.count, 0);
    if (!total) return this.empty(ink, 'No data');
    const { xLabel, discrete } = this.options;
    const x0 = this.bars[0].from, x1 = this.bars.at(-1).to, most = Math.max(...this.bars.map((bar) => bar.count)) / total;
    const right = this.width - MARGIN.right, bottom = this.height - MARGIN.bottom;
    const X = (this.X = (v) => MARGIN.left + ((v - x0) / (x1 - x0)) * (right - MARGIN.left));
    const Y = (v) => bottom - (v / (1.08 * most)) * (bottom - MARGIN.top);
    const xTicks = discrete ? this.bars.map((bar) => (bar.from + bar.to) / 2) : niceTicks(x0, x1, (right - MARGIN.left) / 60);
    this.frame(ink, xTicks, niceTicks(0, 1.08 * most, (bottom - MARGIN.top) / 34), X, Y, xLabel, 'fraction');
    const over = this.at === null ? -1 : this.bars.findIndex((bar) => this.at >= X(bar.from) && this.at < X(bar.to));
    this.bars.forEach((bar, i) => {
      if (!bar.count) return;
      const slot = X(bar.to) - X(bar.from), w = Math.max(1, Math.min(slot - 2, 24)), x = X(bar.from) + (slot - w) / 2, y = Y(bar.count / total);
      ink.fillStyle = bar.colour ?? this.colour.now;
      ink.globalAlpha = over >= 0 && over !== i ? 0.6 : 1;
      ink.beginPath();
      ink.roundRect(x, y, w, bottom - y, [Math.min(4, w / 2, bottom - y), Math.min(4, w / 2, bottom - y), 0, 0]);
      ink.fill();
      ink.globalAlpha = 1;
      ink.strokeStyle = this.colour.axis;                  // a hairline, because the middle of a two-hue scale is as pale as the paper
      ink.lineWidth = 0.75;
      ink.stroke();
    });
    if (over < 0) {
      this.tip.hidden = true;
      return;
    }
    const bar = this.bars[over];
    this.index = over;
    this.showTip(X(bar.to), MARGIN.top, [[`${((100 * bar.count) / total).toFixed(1)}%`, `${bar.count} cells`],
      [discrete ? String((bar.from + bar.to) / 2) : `${format(bar.from)} – ${format(bar.to)}`, xLabel]]);
  }
}
