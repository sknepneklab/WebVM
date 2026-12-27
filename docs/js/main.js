// Builds the page around the App: top bar, tabs, status bar and what lies over the picture.

import { EXAMPLES } from '../examples/index.js';
import { App } from './app.js';
import { live } from './ui/controls.js';
import { $, format, h } from './ui/dom.js';
import { GRAPHS, clock, graphKey } from './ui/graphs.js';
import { icon } from './ui/icons.js';
import { updateLegends } from './ui/legend.js';
import { panels } from './ui/panels.js';
import { Sidebar } from './ui/sidebar.js';
import { makeTools } from './tools/index.js';
import { direction, strength } from './order.js';
import { movesCentres, usesMyosin } from './scene.js';
import { orderQuantity, shownQuantity } from './view/colour.js';

function start() {
  const app = new App();
  window.vertexModel = app;                        // for looking around in the console, and for tests
  app.sidebar = new Sidebar(panels(app));
  app.tools = makeTools(app);
  app.tool = app.tools[0];
  topBar(app);
  statusBar(app);
  toolbar(app);
  overPicture(app);
  keys(app);
  return app;
}

function topBar(app) {
  const labelled = (id, name, label, onclick) => {
    $(id).replaceChildren(h('span', { class: 'button__icon', html: icon(name, 18) }), h('span', { class: 'button__label' }, label));
    $(id).onclick = onclick;
  };
  $('exampleSelect').append(...EXAMPLES.map((e) => h('option', { value: e.id }, e.label)));
  $('exampleSelect').onchange = async (event) => {
    await app.openExample(event.target.value);
    app.sidebar.open('guide');
  };
  app.on('scene', () => { $('exampleSelect').value = app.scene.id; });
  const run = () => labelled('runPauseBtn', app.running ? 'pause' : 'run', app.running ? 'Pause' : 'Run', () => app.toggle());
  app.on('running', run);
  run();
  labelled('stepBtn', 'step', 'Step', () => app.step());
  labelled('resetBtn', 'reset', 'Reset', () => app.reset());
  $('snapshotBtn').innerHTML = icon('snapshot', 18);
  $('snapshotBtn').onclick = () => app.savePicture();
  $('recenterViewBtn').innerHTML = icon('recenter', 18);
  $('recenterViewBtn').onclick = () => app.viewer.fit();
  $('themeToggleBtn').onclick = () => app.setTheme(document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark');
  app.setTheme(document.documentElement.dataset.theme);
}

function polygonSize(points) {
  let area = 0, perimeter = 0;
  points.forEach(([x, y], i) => {
    const [x2, y2] = points[(i + 1) % points.length];
    area += (x * y2 - x2 * y) / 2;
    perimeter += Math.hypot(x2 - x, y2 - y);
  });
  return { area, perimeter };
}

function statusBar(app) {
  const value = (read) => live(app, () => (app.frame ? read(app.frame.status, app.frame) : '—'));
  $('statusbar').append(...[
    [live(app, () => (clock(app) === 'strain' ? 'Strain' : 'Time')), (s) => (clock(app) === 'strain' ? s.strain : s.time).toFixed(2)],
    ['Steps', (s) => String(s.steps)],
    ['Frames/s', () => (app.running && Number.isFinite(app.viewer.fps) ? app.viewer.fps.toFixed(0) : '—')],
    ['Cells', (s) => String(s.cells)],
    ['Energy per cell', (s) => format(s.energy / s.cells)],
    ['Mean shape index', (s, f) => f.meanShape.toFixed(3)],
    ['T1s', (s) => String(s.lastingFlips)],
  ].map(([name, read]) => h('div', { class: 'statusbar__item' }, h('span', {}, name), h('strong', {}, value(read)))));
}

function toolbar(app) {
  const bar = $('toolbar');
  const buttons = app.tools.map((tool) => (tool ? h('button', {
    type: 'button', class: 'toolbar__tool', title: `${tool.label} (${tool.key.toUpperCase()})`, 'aria-label': tool.label, 'aria-keyshortcuts': tool.key,
    html: icon(tool.icon, 20), onclick: () => app.useTool(tool),
  }) : h('hr', {})));
  bar.append(...buttons);
  bar.hidden = false;
  const update = () => {
    $('overlayCanvas').classList.toggle('is-aiming', app.tool !== app.tools[0]);
    app.tools.forEach((tool, i) => {
      if (!tool) return;
      buttons[i].setAttribute('aria-pressed', String(tool === app.tool));
      buttons[i].setAttribute('aria-disabled', String(!!tool.available?.(app)));
    });
  };
  app.on('tool', update);
  for (const event of ['tissue', 'model'])
    app.on(event, () => {
      if (app.tool.available?.(app)) app.useTool(app.tools[0]);
      update();
    });
  update();
}

function overPicture(app) {
  // Colour bars
  let lastLegend = 0;
  app.on('coloured', () => {
    const now = performance.now(), { view, activity } = app.scene;
    const key = [view.cells, view.junctions, view.map, view.flow, view.tensors, view.directors, view.p, view.radius > 0, activity.v0 > 0, activity.zeta !== 0, activity.axis, app.viewer.dark].join('|');
    if (key === app.legendKey && app.running && now - lastLegend < 250) return;
    app.legendKey = key;
    lastLegend = now;
    updateLegends(app);
  });

  const zoom = () => { $('zoomLabel').textContent = `${Math.round((100 * app.viewer.camera.scale) / app.viewer.camera.fitted)}%`; };
  app.on('view', zoom);
  zoom();

  // One graph can lie on the picture
  let card = null;
  const showGraph = () => {
    const spec = GRAPHS[app.scene.view.graph], box = $('graphCard');
    box.hidden = !spec;
    box.replaceChildren();
    card = null;
    if (!spec) return app.viewer.cover(0);
    const graph = spec.make();
    box.append(h('div', { class: 'graph-card__head' }, h('strong', {}, spec.label),
      h('button', { type: 'button', class: 'notice__close', 'aria-label': 'Close graph', onclick: () => app.change('view', 'graph', 'none') }, '×')), graph.element, ...[graphKey(spec)].filter(Boolean));
    card = { refresh: () => spec.fill(graph, app) };
    card.refresh();
    app.viewer.cover(innerWidth > 1000 ? box.offsetWidth + 12 : 0);
  };
  app.on('graph', showGraph);
  app.on('scene', showGraph);
  app.on('refresh', () => card?.refresh());
  app.on('t1done', () => card?.refresh());

  // What is under the pointer
  const describe = (p) => {
    const box = $('hoverCard'), g = app.viewer.geometry;
    const show = p && p.cell >= 0 && !$('overlayCanvas').classList.contains('is-dragging') && app.tool.describes !== false;
    box.hidden = !show;
    if (!show) return;
    const points = g.polygon(p.cell), wound = g.c.cellKind[p.cell] === 1;
    const { area, perimeter } = polygonSize(points);
    const { view } = app.scene, quantity = shownQuantity(app.scene), value = app.frame.cellValues?.[p.cell];
    const rows = [['area', format(area)], ['shape index', (perimeter / Math.sqrt(area)).toFixed(2)], [wound ? 'sides' : 'neighbours', String(points.length)]];
    if (!wound && quantity && Number.isFinite(value) && !['area', 'shape', 'sides'].includes(view.cells)) rows.unshift(quantity.names ? ['', quantity.names[value]] : [quantity.label.toLowerCase(), format(value) + (quantity.unit ?? '')]);
    const { directors } = app.frame;
    if (!wound && directors && (view.directors || view.cells === 'order')) {
      if (view.cells !== 'order') rows.unshift([`${orderQuantity(view).label.toLowerCase()} ${orderQuantity(view).symbol}`, strength(directors, p.cell, view.p).toFixed(2)]);
      rows.splice(1, 0, ['direction', `${Math.round((180 / Math.PI) * direction(directors, p.cell, view.p))}°`]);
    }
    box.replaceChildren(h('div', { class: 'hover-card__title' }, wound ? 'Wound' : `Cell ${g.c.cellId[p.cell]}`),
      ...rows.map(([name, text]) => h('div', {}, h('strong', {}, text), ` ${name}`)));
    const { width, height } = app.viewer.camera;
    box.style.left = `${p.sx + 18 + box.offsetWidth > width ? p.sx - 14 - box.offsetWidth : p.sx + 18}px`;
    box.style.top = `${Math.min(height - box.offsetHeight - 8, p.sy + 18)}px`;
  };
  app.on('hover', describe);
  app.on('refresh', () => describe(app.viewer.pointer && app.viewer.look(app.viewer.pointer.sx, app.viewer.pointer.sy)));

  // What is selected, and what can be done with it
  let shown = '';
  const inspect = () => {
    if (!app.frame) return;
    const { junction } = app.selection, { cell: c, junction: j } = app.frame, cells = app.selectedCells();
    const all = [...app.selection.cells];
    let title = '', rows = [], actions = [];
    const { growth } = app.scene, edit = (what, options) => () => app.editSelection(what, options);
    if (all.length === 1 && c?.id === all[0]) {
      title = c.kind === 'wound' ? 'Wound' : `Cell ${c.id}`;
      rows = [['area', format(c.area)], ['perimeter', format(c.perimeter)], ['shape', (c.perimeter / Math.sqrt(c.area)).toFixed(3)], ['sides', String(c.sides)]];
      if (c.kind === 'cell') rows.push(['A₀', format(c.A0)], ['P₀', format(c.P0)], ['pressure', format(c.pressure)], ['energy', format(c.energy)]);
      if (c.kind === 'cell' && usesMyosin(app.scene)) rows.push(['myosin', format(c.myosin)], ['type', c.type ? 'active' : 'passive']);
      if (c.leaving) rows.push(['', 'Leaving the tissue.']);
      else if (c.goal !== c.size) rows.push(['', c.goal > c.size ? 'Growing.' : 'Shrinking.']);
    } else if (cells.length > 1) {
      const { placeOfCell } = app.viewer.geometry, areas = cells.map((id) => polygonSize(app.viewer.geometry.polygon(placeOfCell.get(id))).area);
      const total = areas.reduce((x, y) => x + y, 0);
      title = `${cells.length} cells`;
      rows = [['total area', format(total)], ['mean area', format(total / cells.length)]];
    } else if (junction >= 0 && j?.id === junction) {
      title = `Junction ${j.id}`;
      rows = [['length', format(j.length)], ['tension', format(j.tension)], ['', movesCentres(app.scene) ? 'Flips by itself when its length reaches zero.' : j.refusal || 'Can flip once it is short enough.']];
      if (!movesCentres(app.scene)) actions = [['cut', 'Cut', edit('cut')], ['fuse', 'Fuse', edit('fuse')], ['flip', 'Flip', edit('flip')]];
    }
    if (cells.length)
      actions = [
        ['remove', 'Remove', edit('remove')], ...(movesCentres(app.scene) ? [] : [['cut', 'Cut', edit('cut')]]), ['divide', 'Divide', edit('divide', { grow: growth.daughtersGrow })],
        ['grow', 'Grow', edit('resize', { factor: growth.step })], ['shrink', 'Shrink', edit('resize', { factor: 1 / growth.step })],
        ...(cells.length > 1 && !movesCentres(app.scene) ? [['fuse', 'Fuse', edit('fuse')]] : []),
        app.allActive(cells) ? ['calm', 'Make passive', edit('calm')] : ['activate', 'Make active', edit('activate')],
      ];
    const what = `${title}|${actions.map((a) => a[0])}|${growth.step}|${growth.daughtersGrow}`, box = $('inspector');
    const list = () => h('dl', {}, ...rows.flatMap(([name, value]) => (name ? [h('dt', {}, name), h('dd', {}, value)] : [h('dd', { class: 'inspector__wide' }, value)])));
    if (what === shown) {                            // only the numbers have changed; leave the buttons alone
      box.querySelector('dl')?.replaceWith(list());
      return;
    }
    shown = what;
    box.replaceChildren(...(title ? [h('div', { class: 'inspector' },
      h('div', { class: 'inspector__head' }, h('strong', {}, title),
        h('button', { type: 'button', class: 'notice__close', 'aria-label': 'Clear the selection', onclick: () => app.select() }, '×')),
      list(),
      actions.length > 0 && h('div', { class: 'inspector__actions' }, ...actions.map(([name, label, onclick]) =>
        h('button', { type: 'button', class: 'button', onclick }, h('span', { html: icon(name, 15) }), label))))] : []));
  };
  app.on('refresh', inspect);
  app.on('selection', inspect);
}

function keys(app) {
  addEventListener('keydown', (event) => {
    if (event.metaKey || event.ctrlKey || event.altKey || event.target.closest('input, select, textarea')) return;
    const removeSelection = () => app.editSelection(app.selection.junction >= 0 ? 'cut' : 'remove');
    const actions = {
      ' ': () => app.toggle(),
      '.': () => app.step(),
      0: () => app.viewer.fit(),
      Delete: removeSelection,
      Backspace: removeSelection,
      // One thing at a time: a stroke that is being drawn, an open drawer, the tool, the selection
      Escape: () => app.tool.cancel?.() || app.sidebar.closeDrawer() || (app.tool !== app.tools[0] ? app.useTool(app.tools[0]) : app.select()),
    };
    const tool = app.tools.find((t) => t?.key === event.key.toLowerCase());
    const action = actions[event.key] ?? (tool && (() => app.useTool(tool)));
    if (!action || (event.key === ' ' && event.target.closest('button'))) return;
    event.preventDefault();
    action();
    app.viewer.invalidate();
  });
}

try {
  const app = start();
  await app.engine.ready;
  await app.openExample(new URL(location.href).searchParams.get('example'));
} catch (error) {
  console.error(error);
  const box = $('notice');
  box.hidden = false;
  box.classList.add('is-problem');
  box.textContent = `The page could not start. ${error.message}`;
}
