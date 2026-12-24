// The tabs of the side panel.

import { EXAMPLES } from '../../examples/index.js';
import { REFERENCES } from '../references.js';
import { CELL_QUANTITIES, JUNCTION_QUANTITIES, shownQuantity } from '../view/colour.js';
import { controls, live, metrics } from './controls.js';
import { download, format, h } from './dom.js';
import { GRAPHS, histogram } from './graphs.js';

const p0 = '<i>p</i><sub>0</sub>', A0 = '<i>A</i><sub>0</sub>', kA = '<i>k</i><sub>A</sub>', kP = '<i>k</i><sub>P</sub>';
const v0 = '<i>v</i><sub>0</sub>', Dr = '<i>D</i><sub>r</sub>';
const button = (label, onclick, properties = {}) => h('button', { type: 'button', class: 'button', onclick, ...properties }, label);

export function panels(app) {
  const { slider, select, checkbox, choice, section } = controls(app);

  // ---------------------------------------------------------------- Tissue
  function tissue(panel) {
    const { tissue: t } = app.scene, open = t.boundary === 'open', disc = open && t.shape === 'disc';
    const box = t.sizeBy === 'box';
    panel.append(
      section('Tissue',
        choice('tissue', 'boundary', 'Boundary', [['periodic', 'Periodic'], ['open', 'Open']]),
        open && choice('tissue', 'shape', 'Outline', [['disc', 'Disc'], ['rectangle', 'Rectangle']]),
        slider('tissue', 'cells', 'Number of cells', { min: open ? 7 : 25, max: 1500, step: 1, onRelease: true }),
        choice('tissue', 'sizeBy', 'Set the size by', [['cell', 'Mean cell area'], ['box', open ? 'Tissue size' : 'Box size']]),
        !box && slider('tissue', 'cellArea', 'Mean cell area', { min: 0.25, max: 4, step: 0.05, onRelease: true }),
        !box && !disc && slider('tissue', 'aspect', 'Width / height', { min: 0.25, max: 4, step: 0.05, onRelease: true }),
        box && slider('tissue', 'boxX', disc ? 'Diameter' : 'Width', { min: 5, max: 60, step: 0.5, onRelease: true }),
        box && !disc && slider('tissue', 'boxY', 'Height', { min: 5, max: 60, step: 0.5, onRelease: true }),
        choice('tissue', 'lattice', 'Arrangement', [['random', 'Disordered'], ['hexagonal', 'Honeycomb']]),
        t.lattice === 'random' && slider('tissue', 'relax', 'Regularity', { min: 0, max: 30, step: 1, onRelease: true, hint: 'More steps make the cells more alike.' }),
        checkbox('tissue', 'settle', 'Relax before the start'),
        h('div', { class: `action-row${t.lattice === 'random' ? '' : ' action-row--single'}` },
          t.lattice === 'random' && button('Another seed', () => app.change('tissue', 'seed', 1 + Math.floor(Math.random() * 1e6))),
          button('Start again', () => app.reset())),
        h('p', { class: 'help-text' }, live(app, () => {
          const s = app.frame?.status;
          if (!s) return '';
          return `Now: ${s.cells} cells${s.wounds ? `, ${s.wounds} wound${s.wounds > 1 ? 's' : ''}` : ''}, mean area ${format(s.meanArea)}`
            + (s.periodic ? `, box ${format(s.lx, 4)} × ${format(s.ly, 4)}` : '') + '. Changes in this section make a new tissue.';
        }))),
      section('Mechanics',
        h('p', { class: 'equation', html: `<i>E</i> = Σ [ ${kA} (<i>A</i> − ${A0})² + ${kP} (<i>P</i> − <i>P</i><sub>0</sub>)² ]<br><i>P</i><sub>0</sub> = ${p0} √${A0}` }),
        slider('mechanics', 'p0', `Target shape index ${p0}`, { min: 3, max: 4.4, step: 0.01 }),
        slider('mechanics', 'A0', `Preferred area ${A0}`, { min: 0.25, max: 4, step: 0.01 }),
        h('div', { class: 'action-row action-row--single' }, button('Set A₀ to the mean area', () => {
          app.change('mechanics', 'A0', +app.frame.status.meanArea.toPrecision(4));
          app.sidebar.renderPanel();
        })),
        h('div', { class: 'model-status' }, live(app, () => {
          const s = app.frame?.status;
          if (!s) return '';
          const { p0: p, A0: a } = app.scene.mechanics, real = (p * Math.sqrt(a)) / Math.sqrt(s.meanArea);
          const ratio = a / s.meanArea;
          const squeeze = ratio > 1.005 ? 'cells want to be larger than they are' : ratio < 0.995 ? 'cells want to be smaller than they are' : 'cells have the area they want';
          return `P₀/√⟨A⟩ = ${real.toFixed(3)}: ${real < 3.81 ? 'rigid side' : 'fluid side'} of 3.81; ${squeeze}.`;
        })),
        slider('mechanics', 'kA', `Area stiffness ${kA}`, { min: 0, max: 10, step: 0.05 }),
        slider('mechanics', 'kP', `Perimeter stiffness ${kP}`, { min: 0, max: 10, step: 0.05 })),
      section('Self-propulsion',
        slider('activity', 'v0', `Speed ${v0}`, { min: 0, max: 1, step: 0.01, hint: 'Every cell pushes itself along a direction of its own. If all of them push the same way, the tissue moves with this speed.' }),
        slider('activity', 'Dr', `Turning rate ${Dr}`, { min: 0, max: 3, step: 0.05, hint: `Directions turn at random. A cell forgets where it was heading after a time of about 1/${Dr}.` }),
        h('div', { class: 'model-status' }, live(app, () => {
          const { v0: v, Dr: rate } = app.scene.activity;
          if (!(v > 0)) return 'The cells do not push.';
          return rate > 0 ? `A cell keeps its direction for a time of about ${format(1 / rate)}. A tissue that moves as one gets ${format(v / rate)} far in that time.` : 'The cells never turn.';
        }))),
      section('Free edges',
        slider('mechanics', 'woundTension', 'Line tension around wounds', { min: 0, max: 5, step: 0.05, hint: 'Acts like a purse string that pulls a wound shut.' }),
        open && slider('mechanics', 'outlineTension', 'Line tension of the outline', { min: 0, max: 5, step: 0.05 })),
      section('Growth and division',
        checkbox('growth', 'daughtersGrow', 'Daughters grow to the size of their parent'),
        slider('growth', 'rate', 'Growth rate', { min: 0.01, max: 1, step: 0.01, hint: 'Change of the preferred area per unit time, in units of <i>A</i><sub>0</sub>. Removed cells shrink at the same rate.' }),
        slider('growth', 'step', 'Grow by this factor', { min: 1.05, max: 3, step: 0.05, hint: 'For each click with the tool.' })),
      section('Noise',
        slider('dynamics', 'noise', 'Strength of the noise <i>T</i>', { min: 0, max: 0.05, step: 0.0005, hint: 'Shakes every vertex. A free vertex would diffuse with constant <i>T</i>/<i>ζ</i>.' })),
    );
  }

  // --------------------------------------------------------------- Display
  function display(panel) {
    const names = (quantities) => [['plain', 'Plain'], ...Object.entries(quantities).map(([key, q]) => [key, q.label])];
    const held = h('input', { type: 'checkbox', onchange: () => app.hold(held.checked) });
    held.checked = app.viewer.cellScale.held;
    panel.append(
      section('Colour',
        select('view', 'cells', 'Cells', names(CELL_QUANTITIES)),
        select('view', 'junctions', 'Junctions', names(JUNCTION_QUANTITIES)),
        select('view', 'map', 'Colours for amounts', [['viridis', 'Viridis'], ['blues', 'Blues']]),
        h('label', { class: 'checkbox' }, held, 'Keep the present colour range'),
        h('p', { class: 'help-text' }, 'Shape, area, pressure and tension have a natural reference value. They are always shown in blue below it and red above. The direction of the push only shows if the cells push themselves.')),
      section('Lines and marks',
        slider('view', 'lineWidth', 'Width of junctions', { min: 0, max: 3, step: 0.1 }),
        checkbox('view', 'trails', 'Paths of cell centres'),
        checkbox('view', 'centres', 'Cell centres'),
        select('view', 'arrows', 'Arrows', [['none', 'None'], ['direction', 'Direction of the push'], ['velocity', 'Velocity']]),
        app.scene.tissue.boundary === 'periodic' && checkbox('view', 'box', 'Periodic box'),
        app.scene.tissue.boundary === 'periodic' && checkbox('view', 'copies', 'Periodic copies')),
      section('Graph on the picture',
        select('view', 'graph', 'Show', [['none', 'None'], ...Object.entries(GRAPHS).map(([key, g]) => [key, g.label])])),
    );
  }

  // -------------------------------------------------------------- Analysis
  function analysis(panel) {
    const status = (read) => () => (app.frame ? read(app.frame.status, app.frame) : NaN);
    panel.append(h('section', { class: 'panel-section' }, h('h2', {}, 'Now'), metrics(app, [
      ['Cells', status((s) => String(s.cells))],
      ['Wounds', status((s) => String(s.wounds))],
      ['Mean area ⟨<i>A</i>⟩', status((s) => s.meanArea)],
      ['Mean shape index', status((s, f) => f.meanShape.toFixed(3))],
      ['Energy per cell', status((s) => s.energy / s.cells)],
      ['T1s, lasting', status((s) => String(s.lastingFlips))],
      ['T1s, all flips', status((s) => String(s.flips))],
      ['Folded cells', status((s) => String(s.folded))],
    ]), h('p', { class: 'help-text' }, 'A junction can flip back and forth while four cells almost meet in a point. Lasting T1s leave those out.')));

    const bars = histogram(app);
    panel.append(h('section', { class: 'panel-section' },
      h('h2', {}, `Distribution: ${(shownQuantity(app.scene)?.label ?? 'nothing chosen').toLowerCase()}`),
      !shownQuantity(app.scene) ? h('p', { class: 'help-text' }, 'Colour the cells by a quantity on the Display tab to see how it is distributed.') : bars.element));
    app.shownGraphs.add({ element: bars.element, refresh: () => bars.fill() });

    for (const [key, spec] of Object.entries(GRAPHS)) {
      if (key === 'barrier' && !app.t1.x.length && !app.t1.past.length) continue;
      if (key === 'wound' && !app.history.rows.some((row) => row.woundArea > 0)) continue;
      const graph = spec.make();
      panel.append(h('section', { class: 'panel-section' }, h('h2', {}, spec.label), graph.element,
        key === 'msd' && h('div', { class: 'action-row action-row--single' }, button('Start measuring from now', () => app.measureAgain()))));
      app.shownGraphs.add({ element: graph.element, refresh: () => spec.fill(graph, app) });
    }
  }

  // -------------------------------------------------------------- Numerics
  function numerics(panel) {
    panel.append(
      section('Time',
        slider('dynamics', 'stepsPerFrame', 'Steps per frame', { min: 1, max: 100, step: 1, hint: 'How fast the simulation runs on screen.' }),
        slider('dynamics', 'dt', 'Time step Δ<i>t</i>', { min: 0.001, max: 0.05, step: 0.001, hint: 'Has to be shorter for stiffer or larger cells. The run stops if it is too long.' }),
        slider('dynamics', 'friction', 'Friction <i>ζ</i>', { min: 0.1, max: 10, step: 0.1 })),
      section('T1 transitions',
        checkbox('flips', 'enabled', 'Short junctions flip'),
        slider('flips', 'minLength', 'Flip below this length', { min: 0.005, max: 0.1, step: 0.005 }),
        slider('flips', 'newLength', 'Length after the flip', { min: 0.01, max: 0.2, step: 0.005 }),
        h('p', { class: 'help-text' }, 'Both lengths are in units of the cell size, √(mean area) at the start. Junctions that touch the edge of an open tissue never flip.')));
  }

  // ---------------------------------------------------------------- Export
  function exporting(panel) {
    const message = h('p', { class: 'help-text', role: 'status' });
    const input = h('input', {
      type: 'file', accept: 'application/json,.json', hidden: true,
      onchange: async () => {
        const file = input.files[0];
        input.value = '';
        if (!file) return;
        try {
          await app.loadScene(JSON.parse(await file.text()));
          app.sidebar.renderPanel();
        } catch (error) {
          message.textContent = `Not loaded. ${error instanceof SyntaxError ? 'This file is not valid JSON.' : error.message}`;
        }
      },
    });
    const scene = () => JSON.stringify({ ...app.scene, id: 'free' }, null, 2);
    const group = (title, text, ...children) => h('section', { class: 'panel-section' }, h('h2', {}, title),
      h('p', { class: 'panel-section__desc' }, text), h('div', { class: 'action-row' }, ...children));
    panel.append(
      group('Picture', 'The tissue as it is on screen, as a PNG file.', button('Save picture', () => app.savePicture())),
      group('Settings', 'All settings as a JSON file. Loading it makes the same tissue again. Cuts and other changes made by hand are not included.',
        button('Save settings', () => download('vertex-model-scene.json', scene(), 'application/json')), button('Load settings', () => input.click())),
      group('Data', 'Tables in CSV format: one row per cell as it is now, or one row per recorded instant.',
        button('Cells', () => app.saveCells()), button('Time series', () => app.saveHistory())),
      input, message,
      h('section', { class: 'panel-section' }, h('h2', {}, 'Settings now'),
        h('textarea', { readonly: true, 'aria-label': 'Settings as JSON', spellcheck: 'false' }, scene())),
    );
  }

  // ----------------------------------------------------------------- Guide
  const rich = (tag, html, properties = {}) => h(tag, { ...properties, html });

  function guide(panel) {
    const example = EXAMPLES.find((e) => e.id === app.scene.id);
    if (example) {
      const { intro, sections, references = [] } = example.guide;
      panel.append(h('section', { class: 'panel-section guide' },
        h('h2', {}, example.label), rich('p', intro),
        ...sections.flatMap((s) => [
          h('h3', {}, s.title),
          ...(s.body ?? []).map((text) => rich('p', text)),
          s.tries && h('div', { class: 'tries' }, ...s.tries.map((t) => button(t.label, () => app.attempt(t)))),
          s.list && h('ul', {}, ...s.list.map((text) => rich('li', text))),
        ])));
      if (references.length) panel.append(sources('Further reading', references));
    }
    panel.append(h('section', { class: 'panel-section guide' },
      h('h2', {}, 'The model'),
      rich('p', 'The tissue is a flat sheet of polygons without gaps. The degrees of freedom are the <b>vertices</b>, the points where three cells meet. Straight <b>junctions</b> connect them.'),
      rich('p', `<i>E</i> = Σ<sub>cells</sub> [ ${kA} (<i>A</i> − ${A0})² + ${kP} (<i>P</i> − <i>P</i><sub>0</sub>)² ]`, { class: 'equation' }),
      rich('p', `The first term resists changes of the area <i>A</i>, because cells keep their volume and height. The second describes the cortex of the cell and adhesion between cells. Contraction favours a short perimeter, and adhesion a long one. Together they set the preferred perimeter <i>P</i><sub>0</sub> = ${p0} √${A0}.`),
      rich('p', `${A0} need not equal the area the cells really have. If it does not, a confined tissue is <b>frustrated</b>: it stays under pressure or tension.`),
      rich('p', '<i>ζ</i> d<b>r</b><sub><i>i</i></sub>/d<i>t</i> = −∂<i>E</i>/∂<b>r</b><sub><i>i</i></sub> + push + noise', { class: 'equation' }),
      rich('p', 'Inertia plays no role on the scale of a cell. Every vertex moves with a velocity proportional to the force on it.'),
      h('h3', {}, 'Self-propulsion'),
      rich('p', `Cells can crawl over the surface they sit on. Each cell has a direction <b>n</b> and pushes itself along it with a force <i>f</i> <b>n</b>, shared equally by its vertices. A vertex feels the pushes of all cells around it.`),
      rich('p', `<i>f</i> = 2<i>ζ</i>${v0}, because a tissue has two vertices for every cell. The angle of <b>n</b> diffuses with the constant ${Dr}. The push does not come from an energy: it is work done by the cells.`),
      h('h3', {}, 'Tension and pressure'),
      rich('p', `Each of the two cells next to a junction pulls on it with 2${kP}(<i>P</i> − <i>P</i><sub>0</sub>). The junction tension is the sum. It is positive if the junction pulls its ends together. Pressure is positive if a cell pushes outwards.`),
    ));
    panel.append(sources('About vertex models', ['farhadifar2007', 'fletcher2014', 'alt2017']));
  }

  function sources(title, keys) {
    return h('section', { class: 'panel-section' }, h('h2', {}, title), h('ul', { class: 'sources' },
      ...keys.map((key) => h('li', {}, `${REFERENCES[key][0]}. `, h('a', { href: `https://doi.org/${REFERENCES[key][1]}`, target: '_blank', rel: 'noopener' }, `doi:${REFERENCES[key][1]}`)))));
  }

  // --------------------------------------------------------------- Credits
  function credits(panel) {
    panel.append(h('section', { class: 'panel-section guide' }, h('h2', {}, 'Credits'),
      h('p', {}, h('b', {}, 'Rastko Sknepnek'), h('br'), 'University of Dundee'),
      h('p', {}, 'The engine is C++ compiled to WebAssembly and runs entirely in your browser. It is built on the core of AJM, a research code for tissue mechanics.'),
      h('p', {}, 'The look of the page is that of Active Matter Explorer.'),
      h('p', {}, 'Released under the MIT licence.')));
  }

  return [
    { id: 'guide', label: 'Guide', icon: 'notes', render: guide },
    { id: 'tissue', label: 'Tissue', icon: 'tissue', render: tissue },
    { id: 'display', label: 'Display', icon: 'visualisation', render: display },
    { id: 'analysis', label: 'Analysis', icon: 'analysis', render: analysis },
    { id: 'numerics', label: 'Numerics', icon: 'parameters', render: numerics },
    { id: 'export', label: 'Export', icon: 'export', render: exporting },
    { id: 'credits', label: 'Credits', icon: 'credits', render: credits },
  ];
}
