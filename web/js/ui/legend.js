// The colour bars on the picture, and the same bars in an exported picture.

import { JUNCTION_QUANTITIES, shownQuantity, unpack } from '../view/colour.js';
import { $, format, h } from './dom.js';

/** What is coloured at the moment: [{ quantity, scale, colours, line }]. */
function active(app) {
  const { view } = app.scene, { viewer } = app, list = [];
  if (viewer.cellTable) list.push({ quantity: shownQuantity(app.scene), scale: viewer.cellScale, colours: viewer.cellTable });
  if (viewer.junctionTable) list.push({ quantity: JUNCTION_QUANTITIES[view.junctions], scale: viewer.junctionScale, colours: viewer.junctionTable, line: true });
  return list;
}

const gradient = (colours) => `linear-gradient(to right, ${Array.from({ length: 17 }, (_, i) => unpack(colours[Math.min(255, i * 16)])).join(', ')})`;

function labels({ quantity, scale }) {
  if (quantity.cyclic) return quantity.cyclic;
  if (scale.centre === undefined) return [format(scale.low), '', format(scale.high)];
  return [format(scale.low), format(scale.centre), format(scale.high)];
}

export function updateLegends(app) {
  $('legends').replaceChildren(...active(app).map((item) => {
    const { quantity, scale, colours, line } = item;
    const title = h('div', { class: 'legend__title' }, quantity.label, quantity.symbol && h('span', {}, ` ${quantity.symbol}`));
    if (quantity.discrete)
      return h('div', { class: 'legend' }, title, h('div', { class: 'legend__steps' }, ...[4, 5, 6, 7, 8].map((n) =>
        h('div', {}, h('i', { style: `background:${unpack(scale.colour(n, colours))}` }), n === 4 ? '≤4' : n === 8 ? '≥8' : String(n)))));
    return h('div', { class: 'legend' }, title,
      h('div', { class: `legend__bar${line ? ' legend__bar--line' : ''}`, style: `background:${gradient(colours)}` }),
      h('div', { class: 'legend__labels' }, ...labels(item).map((text) => h('span', {}, text))),
      quantity.below && h('div', { class: 'legend__words' }, h('span', {}, quantity.below), h('span', {}, quantity.above)));
  }));
}

/** Draw legends and a line of text with the main settings into an exported picture. */
export function drawLegends(ink, app, canvas, ratio) {
  const css = getComputedStyle(document.documentElement), token = (name) => css.getPropertyValue(name).trim();
  const paper = token('--paper'), text = token('--fg-1'), font = token('--font-sans');
  ink.save();
  ink.scale(ratio, ratio);
  const width = canvas.width / ratio, height = canvas.height / ratio;
  let y = 12;
  const box = (x, top, w, tall) => {
    ink.globalAlpha = 0.88;
    ink.fillStyle = paper;
    ink.beginPath();
    ink.roundRect(x, top, w, tall, 6);
    ink.fill();
    ink.globalAlpha = 1;
    ink.fillStyle = text;
  };
  ink.textBaseline = 'top';
  for (const item of active(app)) {
    const { quantity, scale, colours } = item;
    box(12, y, 200, 52);
    ink.font = `600 12px ${font}`;
    ink.textAlign = 'left';
    ink.fillText(quantity.label, 22, y + 7);
    const shown = quantity.discrete ? [4, 5, 6, 7, 8] : Array.from({ length: 180 }, (_, i) => scale.low + ((i + 0.5) / 180) * (scale.high - scale.low));
    shown.forEach((v, i) => {
      ink.fillStyle = unpack(scale.colour(v, colours));
      ink.fillRect(22 + (i * 180) / shown.length, y + 24, 180 / shown.length + 0.5, 9);
    });
    ink.fillStyle = text;
    ink.font = `11px ${font}`;
    const marks = quantity.discrete ? ['≤4', '6', '≥8'] : labels(item);
    marks.forEach((mark, i) => {
      ink.textAlign = i === 0 ? 'left' : i === marks.length - 1 ? 'right' : 'center';
      ink.fillText(mark, 22 + (180 * i) / (marks.length - 1), y + 37);
    });
    y += 60;
  }
  const { mechanics, activity } = app.scene, s = app.frame.status;
  const push = activity.v0 > 0 ? ` · v₀ = ${activity.v0} · Dᵣ = ${activity.Dr}` : '';
  const line = `Vertex Model Explorer · ${s.cells} cells · p₀ = ${mechanics.p0} · A₀ = ${mechanics.A0}${push} · t = ${s.time.toFixed(1)}`;
  ink.font = `11px ${font}`;
  ink.textAlign = 'left';
  const w = ink.measureText(line).width;
  box(width - w - 28, height - 32, w + 16, 22);
  ink.fillText(line, width - w - 20, height - 26);
  ink.restore();
}
