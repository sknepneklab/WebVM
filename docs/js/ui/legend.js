// The colour bars on the picture, and the same bars in an exported picture.

import { ColourScale, orderQuantity, ramp, shownOnJunctions, shownQuantity, unpack } from '../view/colour.js';
import { TENSORS } from '../view/fields.js';
import { shearMode } from '../scene.js';
import { $, format, h } from './dom.js';

/** What is coloured at the moment: [{ quantity, scale, colours, line }]. */
function active(app) {
  const { viewer } = app, { view } = app.scene, list = [];
  if (viewer.cellTable) list.push({ quantity: shownQuantity(app.scene), scale: viewer.cellScale, colours: viewer.cellTable });
  if (viewer.junctionTable) list.push({ quantity: shownOnJunctions(app.scene), scale: viewer.junctionScale, colours: viewer.junctionTable, line: true });
  if (view.directors && !viewer.cellTable) {
    const quantity = orderQuantity(view), scale = Object.assign(new ColourScale(), { quantity, low: 0, high: 1 });
    list.push({ quantity, scale, colours: ramp(quantity.ramp, viewer.dark) });
  }
  return list;
}

/** What the longest arrow or bar stands for: [{ title, text }]. */
function scales(app) {
  const { view } = app.scene, { fields } = app.viewer, list = [];
  if (fields.hasFlow && view.flow !== 'none')
    list.push({ title: `Flow of the tissue${shearMode(app.scene) !== 'none' && !view.withShear ? ', less the shear' : ''}`, text: fields.flow.still ? 'nothing moves yet' : `${view.flow === 'arrows' ? 'longest arrows' : 'fastest'}: speed about ${format(fields.flow.unit.value, 2)}` });
  if (view.directors && app.viewer.cellTable && view.cells !== 'order') {
    const { label, symbol } = orderQuantity(view);
    list.push({ title: `Stars: ${label.toLowerCase()} ${symbol}`, text: 'the clearer, the stronger' });
  }
  if (fields.hasTensors && view.tensors !== 'none')
    list.push({ title: TENSORS[view.tensors].label, text: fields.tensors.none ? 'nothing to show yet' : `longest bars: about ${format(fields.tensors.unit.value, 2)}` });
  return list;
}

const gradient = (colours) => `linear-gradient(to right, ${Array.from({ length: 17 }, (_, i) => unpack(colours[Math.min(255, i * 16)])).join(', ')})`;

function labels({ quantity, scale }) {
  if (quantity.cyclic) return quantity.cyclic;
  if (scale.centre === undefined) return [format(scale.low), '', format(scale.high)];
  return [format(scale.low), format(scale.centre), format(scale.high)];
}

export function updateLegends(app) {
  $('legends').replaceChildren(...active(app).map(colourBar), ...scales(app).map(({ title, text }) =>
    h('div', { class: 'legend' }, h('div', { class: 'legend__title' }, title), h('div', { class: 'legend__words' }, text))));
}

function colourBar(item) {
  const { quantity, scale, colours, line } = item;
  const title = h('div', { class: 'legend__title' }, quantity.label, quantity.symbol && h('span', {}, ` ${quantity.symbol}`));
  const steps = stepsOf(quantity);
  if (steps)
    return h('div', { class: 'legend' }, title, h('div', { class: 'legend__steps' }, ...steps.map(([value, name]) =>
      h('div', {}, h('i', { style: `background:${unpack(scale.colour(value, colours))}` }), name))));
  return h('div', { class: 'legend' }, title,
    h('div', { class: `legend__bar${line ? ' legend__bar--line' : ''}`, style: `background:${gradient(colours)}` }),
    h('div', { class: 'legend__labels' }, ...labels(item).map((text) => h('span', {}, text))),
    quantity.below && h('div', { class: 'legend__words' }, h('span', {}, quantity.below), h('span', {}, quantity.above)));
}

/** The separate colours of a quantity that has only a few values, as [value, name]; null for all others. */
function stepsOf(quantity) {
  if (quantity.discrete) return [[4, '≤4'], [5, '5'], [6, '6'], [7, '7'], [8, '≥8']];
  return quantity.names?.map((name, value) => [value, name]) ?? null;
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
    const steps = stepsOf(quantity);
    const shown = steps ? steps.map(([value]) => value) : Array.from({ length: 180 }, (_, i) => scale.low + ((i + 0.5) / 180) * (scale.high - scale.low));
    shown.forEach((v, i) => {
      ink.fillStyle = unpack(scale.colour(v, colours));
      ink.fillRect(22 + (i * 180) / shown.length, y + 24, 180 / shown.length + 0.5, 9);
    });
    ink.fillStyle = text;
    ink.font = `11px ${font}`;
    const marks = steps ? steps.map(([, name]) => name) : labels(item);
    marks.forEach((mark, i) => {
      ink.textAlign = steps ? 'center' : i === 0 ? 'left' : i === marks.length - 1 ? 'right' : 'center';
      ink.fillText(mark, steps ? 22 + (180 * (i + 0.5)) / marks.length : 22 + (180 * i) / (marks.length - 1), y + 37);
    });
    y += 60;
  }
  for (const { title, text: words } of scales(app)) {
    box(12, y, 200, 38);
    ink.textAlign = 'left';
    ink.font = `600 12px ${font}`;
    ink.fillText(title, 22, y + 6);
    ink.font = `11px ${font}`;
    ink.fillText(words, 22, y + 21);
    y += 46;
  }
  const { mechanics, activity } = app.scene, s = app.frame.status;
  const push = activity.v0 > 0 ? ` · v₀ = ${activity.v0} · Dᵣ = ${activity.Dr}` : '';
  const stress = activity.zeta !== 0 ? ` · ζ = ${activity.zeta}` : '';
  const { shear } = app.scene, sheared = shearMode(app.scene) !== 'none' || s.strain !== 0 ? ` · γ = ${s.strain.toFixed(2)}${shear.mode === 'steady' ? ` · rate ${shear.rate}` : ''}` : '';
  const time = shear.mode === 'quasistatic' ? '' : ` · t = ${s.time.toFixed(1)}`;
  const line = `Vertex Model Explorer · ${s.cells} cells · p₀ = ${mechanics.p0} · A₀ = ${mechanics.A0}${push}${stress}${sheared}${time}`;
  ink.font = `11px ${font}`;
  ink.textAlign = 'left';
  const w = ink.measureText(line).width;
  box(width - w - 28, height - 32, w + 16, 22);
  ink.fillText(line, width - w - 20, height - 26);
  ink.restore();
}
