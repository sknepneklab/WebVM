// Controls bound to one setting of the scene, such as mechanics.p0.

import { LIMITS } from '../scene.js';
import { format, h } from './dom.js';

let counter = 0;
const plain = (label) => label.replace(/<[^>]*>/g, '');           // for screen readers

/** Each control reads app.scene[group][key] and reports changes to app.change(group, key, value). */
export function controls(app) {
  const read = (group, key) => app.scene[group][key];

  /** A slider with a number field. The slider covers the usual range; the field accepts everything that is allowed. */
  function slider(group, key, label, { min, max, step, hint, onRelease = false }) {
    const [least, most] = LIMITS[group][key], id = `control-${++counter}`;
    const clean = (value) => Math.min(most, Math.max(least, value));
    const range = h('input', { type: 'range', id, min: String(min), max: String(max), step: String(step) });
    const field = h('input', { type: 'number', min: String(least), max: String(most), step: 'any', 'aria-label': plain(label) });
    const display = (value) => {
      range.value = String(value);
      field.value = String(+Number(value).toPrecision(6));
    };
    const apply = (value, last = true) => {
      if (!Number.isFinite(value)) return display(read(group, key));
      value = clean(value);
      display(value);
      if (last || !onRelease) app.change(group, key, value);
    };
    range.addEventListener('input', () => apply(Number(range.value), false));
    if (onRelease) range.addEventListener('change', () => apply(Number(range.value)));
    field.addEventListener('change', () => apply(field.value === '' ? NaN : Number(field.value)));
    display(read(group, key));
    return h('div', { class: 'control' },
      h('label', { class: 'control__label', for: id }, h('span', { html: label })),
      h('div', { class: 'control__pair' }, range, field),
      hint && h('p', { class: 'help-text', html: hint }));
  }

  function select(group, key, label, options) {
    const id = `control-${++counter}`;
    const element = h('select', { id, onchange: () => app.change(group, key, element.value) },
      ...options.map(([value, text]) => h('option', { value }, text)));
    element.value = read(group, key);
    return h('div', { class: 'control' }, h('label', { class: 'control__label', for: id }, label), element);
  }

  function checkbox(group, key, label) {
    const input = h('input', { type: 'checkbox', onchange: () => app.change(group, key, input.checked) });
    input.checked = read(group, key);
    return h('label', { class: 'checkbox' }, input, h('span', {}, label));
  }

  /** Two or three choices side by side. */
  function choice(group, key, label, options) {
    return h('div', { class: 'control' },
      h('div', { class: 'control__label' }, h('span', { html: label })),
      h('div', { class: 'segmented', role: 'group', 'aria-label': plain(label) },
        ...options.map(([value, text]) => h('button', {
          type: 'button', class: 'segmented__option', 'aria-pressed': String(read(group, key) === value),
          onclick: () => app.change(group, key, value),
        }, text))));
  }

  function section(title, ...children) {
    return h('section', { class: 'panel-section' }, title && h('h2', {}, title), h('div', { class: 'control-list' }, ...children.flat()));
  }

  return { slider, select, checkbox, choice, section };
}

/** Text that is refreshed while the simulation runs. compute(app) returns a string. */
export function live(app, compute, properties = {}) {
  const element = h('span', properties);
  const refresh = () => {
    if (!element.isConnected && element.used) return false;       // its panel is gone; stop listening
    const text = compute();
    if (element.textContent !== text) element.textContent = text;
    if (element.isConnected) element.used = true;
    return true;
  };
  refresh();
  app.live.add(refresh);
  return element;
}

/** A list of names and values, refreshed while the simulation runs. */
export function metrics(app, rows) {
  return h('dl', { class: 'metrics' }, ...rows.flatMap(([name, compute]) =>
    [h('dt', { html: name }), h('dd', {}, live(app, () => {
      const value = compute();
      return typeof value === 'number' ? format(value) : value;
    }))]));
}
