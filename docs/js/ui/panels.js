// The tabs of the side panel.

import { EXAMPLES } from '../../examples/index.js';
import { P_NAMES, PS, showsOrder } from '../order.js';
import { REFERENCES } from '../references.js';
import { movesCentres, shearMode, usesMyosin } from '../scene.js';
import { CELL_QUANTITIES, JUNCTION_QUANTITIES, shownQuantity } from '../view/colour.js';
import { TENSORS } from '../view/fields.js';
import { controls, live, metrics } from './controls.js';
import { download, format, h } from './dom.js';
import { GRAPHS, graphKey, histogram } from './graphs.js';

const p0 = '<i>p</i><sub>0</sub>', A0 = '<i>A</i><sub>0</sub>', kA = '<i>k</i><sub>A</sub>', kP = '<i>k</i><sub>P</sub>';
const v0 = '<i>v</i><sub>0</sub>', Dr = '<i>D</i><sub>r</sub>';
const button = (label, onclick, properties = {}) => h('button', { type: 'button', class: 'button', onclick, ...properties }, label);

export function panels(app) {
  const { slider, select, checkbox, choice, section } = controls(app);

  // ---------------------------------------------------------------- Tissue
  function tissue(panel) {
    const { tissue: t } = app.scene, open = t.boundary === 'open', disc = open && t.shape === 'disc';
    const box = t.sizeBy === 'box', centres = movesCentres(app.scene);
    panel.append(...[
      section('Model',
        !open && choice('model', 'moves', 'What moves', [['vertices', 'Vertices'], ['centres', 'Cell centres']]),
        h('p', { class: 'help-text' }, open ? 'In an open tissue the vertices move. Cell centres can only move in a periodic one.'
          : centres ? 'The active vertex model, also called the self-propelled Voronoi model. Each cell is the region closer to its centre than to any other centre.'
            : 'The vertex model. Vertices are the points where three cells meet.'),
        centres && [
          slider('model', 'repulsion', 'Repulsion between centres', { min: 0, max: 20, step: 0.5, hint: 'Useful for soft cells that push hard. Their centres can come very close, and the run then slows down.' }),
          app.scene.model.repulsion > 0 && slider('model', 'range', 'Range of the repulsion', { min: 0.1, max: 0.8, step: 0.05, hint: 'In units of the cell size.' }),
        ]),
      section('Tissue',
        choice('tissue', 'boundary', 'Boundary', [['periodic', 'Periodic'], ['open', 'Open']]),
        open && choice('tissue', 'shape', 'Outline', [['disc', 'Disc'], ['rectangle', 'Rectangle']]),
        slider('tissue', 'cells', 'Number of cells', { min: open ? 7 : 25, max: 2500, step: 1, onRelease: true }),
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
          const side = real < 3.81 ? (centres ? 'stiff' : 'rigid') : centres ? 'soft' : 'fluid';         // with moving centres there is no sharp transition at rest
          return `P₀/√⟨A⟩ = ${real.toFixed(3)}: ${side} side of 3.81; ${squeeze}.`;
        })),
        slider('mechanics', 'kA', `Area stiffness ${kA}`, { min: 0, max: 10, step: 0.05 }),
        slider('mechanics', 'kP', `Perimeter stiffness ${kP}`, { min: 0, max: 10, step: 0.05 })),
      !open && !centres && shearSection(),
      section('Self-propulsion',
        slider('activity', 'v0', app.scene.wet.enabled ? `Push ${v0}` : `Speed ${v0}`, { min: 0, max: 1, step: 0.01, hint: `Every cell pushes itself along a direction of its own. ${app.scene.wet.enabled ? `The force is 2${v0}. How fast the cells get depends on the friction.` : 'If all of them push the same way, the tissue moves with this speed.'}` }),
        slider('activity', 'Dr', `Turning rate ${Dr}`, { min: 0, max: 3, step: 0.05, hint: `Directions turn at random. A cell forgets where it was heading after a time of about 1/${Dr}.` }),
        h('div', { class: 'model-status' }, live(app, () => {
          const { v0: v, Dr: rate } = app.scene.activity;
          if (!(v > 0)) return 'The cells do not push.';
          if (!(rate > 0)) return 'The cells never turn.';
          return `A cell keeps its direction for a time of about ${format(1 / rate)}.${app.scene.wet.enabled ? '' : ` A tissue that moves as one gets ${format(v / rate)} far in that time.`}`;
        }))),
      activeStress(),
      ...(usesMyosin(app.scene) ? [myosin()] : []),
      frictionSection(),
      !centres && section('Edges',
        open && checkbox('mechanics', 'holdOutline', 'Hold the outline in place'),
        slider('mechanics', 'woundTension', 'Line tension around wounds', { min: 0, max: 5, step: 0.05, hint: 'Acts like a purse string that pulls a wound shut.' }),
        open && slider('mechanics', 'outlineTension', 'Line tension of the outline', { min: 0, max: 5, step: 0.05 })),
      section('Growth and division',
        checkbox('growth', 'daughtersGrow', 'Daughters grow to the size of their parent'),
        slider('growth', 'rate', 'Growth rate', { min: 0.01, max: 1, step: 0.01, hint: 'Change of the preferred area per unit time, in units of <i>A</i><sub>0</sub>. Removed cells shrink at the same rate.' }),
        slider('growth', 'step', 'Grow by this factor', { min: 1.05, max: 3, step: 0.05, hint: 'For each click with the tool.' })),
      !app.scene.wet.enabled && section('Noise',
        slider('dynamics', 'noise', 'Strength of the noise <i>T</i>', { min: 0, max: 0.05, step: 0.0005, hint: `Shakes every ${centres ? 'cell centre. A free one' : 'vertex. A free vertex'} would diffuse with constant <i>T</i>/<i>ζ</i>.` })),
    ].filter(Boolean));
  }

  function shearSection() {
    const mode = shearMode(app.scene), status = (read) => () => (app.frame ? read(app.frame.status) : '');
    return section('Shear',
      select('shear', 'mode', 'Shear the box', [['none', 'Not at all'], ['oscillating', 'To and fro'], ['steady', 'At a steady rate'], ['quasistatic', 'Step by step, at rest in between']]),
      mode === 'oscillating' && [
        h('p', { class: 'equation', html: '<i>γ</i> = <i>γ</i><sub>0</sub> sin(2π<i>t</i>/<i>T</i>)' }),
        slider('shear', 'amplitude', 'Amplitude <i>γ</i><sub>0</sub>', { min: 0.001, max: 0.5, step: 0.001, hint: 'The moduli only describe the tissue if this is small.' }),
        slider('shear', 'period', 'Period <i>T</i>', { min: 0.5, max: 200, step: 0.5 }),
        sweepButton(),
      ],
      mode === 'steady' && slider('shear', 'rate', 'Rate d<i>γ</i>/d<i>t</i>', { min: 0, max: 0.5, step: 0.005 }),
      mode === 'quasistatic' && [
        slider('shear', 'step', 'Strain in one step', { min: 0.001, max: 0.02, step: 0.001 }),
        h('p', { class: 'help-text' }, 'After each step the tissue goes to the nearest state at rest. No time passes, so friction, noise and self-propulsion play no role. Steps per frame are steps on the way to rest.'),
      ],
      h('div', { class: 'model-status' }, live(app, status((s) => `Strain ${s.strain.toFixed(3)}${s.sheared.ready ? `, shear stress ${format(s.sheared.stress)}` : ''}.`))),
      mode !== 'none' && h('p', { class: 'help-text' }, 'The box and all vertices are deformed together, and then the vertices move on their own. The copies of the tissue above and below slide past. To begin without strain, press Reset.'));
  }

  /** A button that tests whether q2 and q6 of a cell are related. */
  function independence() {
    const result = h('p', { class: 'help-text', role: 'status' });
    return h('div', {}, h('div', { class: 'action-row action-row--single' }, button('Are they related?', () => app.try(async () => {
      const { value, p, cells } = await app.engine.send('independence', { first: 2, second: 6 });
      result.textContent = Number.isNaN(value) ? 'All cells have the same order, so there is nothing to compare.'
        : `Distance correlation ${value.toFixed(2)} from ${cells} cells. It is 0 for unrelated quantities and 1 if one follows from the other. `
          + `Of random pairings of the same values, ${p < 0.01 ? 'fewer than 1' : Math.round(100 * p)} in 100 come out at least as high.`;
    }))), result);
  }

  /** Starts or stops the measurement of G' and G'' over many frequencies. */
  function sweepButton() {
    const element = h('div', { class: 'action-row action-row--single' });
    const draw = () => element.replaceChildren(app.shear.sweeping ? button('Stop measuring', () => {
      app.shear.stopSweep();
      app.pause();
    }) : button('Measure over many frequencies', () => app.try(() => app.shear.sweep())));
    draw();
    app.on('sweep', draw);
    return element;
  }

  /** Starts or stops the comparison of the two models at rest. */
  function restButton() {
    const element = h('div', { class: 'action-row action-row--single' });
    const draw = () => element.replaceChildren(app.rest.measuring ? button('Stop measuring', () => app.rest.stop())
      : button('Compare the two models', () => app.try(() => app.rest.measure())));
    draw();
    app.on('rest', draw);
    return element;
  }

  function frictionSection() {
    const { wet } = app.scene;
    return section('Friction',
      !movesCentres(app.scene) && choice('wet', 'enabled', 'Cells rub against', [[false, 'The surface'], [true, 'Each other']]),
      !wet.enabled && slider('dynamics', 'friction', 'Friction with the surface <i>ζ</i>', { min: 0.1, max: 10, step: 0.1 }),
      wet.enabled && [
        slider('wet', 'contact', 'Between neighbours <i>ζ</i><sub>c</sub>', { min: 0, max: 10, step: 0.1, hint: 'Resists cells that slide past each other.' }),
        slider('wet', 'shape', 'Inside a cell <i>η</i>', { min: 0, max: 5, step: 0.05, hint: 'Resists changes of the shape of a cell. If it is small, the time step has to be small too.' }),
        slider('wet', 'side', 'Along junctions <i>ζ</i><sub>s</sub>', { min: 0, max: 5, step: 0.05, hint: 'Resists junctions that stretch, shrink or turn.' }),
        slider('wet', 'surface', 'With the surface <i>ζ</i>', { min: 0, max: 1, step: 0.01, hint: 'On top of the others. The larger it is, the less far a flow reaches.' }),
        usesMyosin(app.scene) && checkbox('wet', 'inMyosin', 'Myosin also feels the viscous stress'),
        h('p', { class: 'help-text' }, `There is no noise with this kind of friction. ${wet.surface > 0 || app.scene.mechanics.holdOutline ? '' : 'Nothing holds the tissue in place, so its mean velocity is set to zero.'}`),
      ]);
  }

  function activeStress() {
    const radius = (key, label) => slider('activity', key, label, { min: key === 'separation' ? 0 : 0.2, max: 1.5, step: 0.01, onRelease: true });
    return section('Active stress',
      h('p', { class: 'equation', html: '<b>σ</b><sub>active</sub> = −<i>ζ</i> <b>Q</b>' }),
      slider('activity', 'zeta', 'Strength <i>ζ</i>', { min: -2, max: 2, step: 0.05, hint: 'Below zero a cell contracts along its axis. Above zero it extends along it. At zero it is passive.' }),
      select('activity', 'axis', 'The axis of a cell follows from', [['shape', 'Its shape'], ['myosin', 'The myosin on its junctions'], ['both', 'Shape and myosin']]),
      choice('activity', 'which', 'Active cells', [['all', 'All'], ['crescent', 'A crescent']]),
      app.scene.activity.which === 'crescent' && [
        radius('outer', 'Inside a circle of this radius'),
        radius('inner', 'Outside a circle of this radius'),
        radius('separation', 'which is higher up by'),
        h('p', { class: 'help-text' }, 'All three are in units of the radius of the tissue.'),
      ],
      h('p', { class: 'help-text' }, 'You can also select cells in the picture and make them active or passive. Reset brings back what is set here.'));
  }

  function myosin() {
    return section('Myosin',
      checkbox('myosin', 'feedback', 'Myosin follows the stress'),
      slider('myosin', 'tau', 'Response time <i>τ</i>', { min: 1, max: 100, step: 1 }),
      slider('myosin', 'shells', 'Neighbour shells', { min: 0, max: 6, step: 1, hint: 'A cell averages the stress over active cells up to this many neighbours away. At 0 it feels only its own.' }),
      choice('myosin', 'start', 'Myosin at the start', [['x', 'Left to right'], ['even', 'Even']]),
      h('p', { class: 'help-text' }, 'With the first choice there is more myosin on junctions that run from left to right. Changing it gives all active cells new myosin at once.'));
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
        h('p', { class: 'help-text' }, 'Shape, area, pressure and tension have a natural reference value. They are always shown in blue below it and red above. The direction of the push only shows if the cells push themselves, and myosin only if it is in use.')),
      section('Lines and marks',
        slider('view', 'lineWidth', 'Width of junctions', { min: 0, max: 3, step: 0.1 }),
        checkbox('view', 'trails', 'Paths of cell centres'),
        checkbox('view', 'centres', 'Cell centres'),
        checkbox('view', 'links', 'Lines between the centres of neighbours'),
        checkbox('view', 'region', 'Outline of the active region'),
        select('view', 'arrows', 'Arrows on cells', [['none', 'None'], ['direction', 'Direction of the push'], ['velocity', 'Velocity']]),
        app.scene.tissue.boundary === 'periodic' && checkbox('view', 'box', 'Periodic box'),
        app.scene.tissue.boundary === 'periodic' && checkbox('view', 'copies', 'Periodic copies')),
      section('Order of the cell shapes',
        choice('view', 'p', 'Symmetry <i>p</i>', PS.map((p) => [p, String(p)])),
        checkbox('view', 'directors', 'A star in every cell'),
        slider('view', 'radius', 'Average over circles of', { min: 0, max: 16, step: 0.5, hint: 'In units of the cell radius √(⟨<i>A</i>⟩/π). At 0 every cell shows its own order.' }),
        h('p', { class: 'help-text', html: `A star has <i>p</i> legs, which point where the ${P_NAMES[app.scene.view.p]} order points. It is as clear as the order is strong. To colour whole cells, choose <b>Order of the shape</b> under Colour.` })),
      section('Flow and deformation',
        select('view', 'flow', 'Flow of the tissue', [['none', 'Not shown'], ['arrows', 'Arrows'], ['tracers', 'Moving tracers']]),
        app.scene.view.flow === 'tracers' && h('p', { class: 'help-text' }, 'Tracers move while the simulation runs. They follow the flow much faster than the cells do.'),
        select('view', 'tensors', 'Bars', [['none', 'Not shown'], ...Object.entries(TENSORS).filter(([key, t]) => !t.needs || t.needs(app.scene) || key === app.scene.view.tensors).map(([key, t]) => [key, t.label])]),
        app.scene.view.tensors !== 'none' && [
          h('p', { class: 'help-text' }, `A bar lies along ${TENSORS[app.scene.view.tensors].about}. Its length is half the difference between this direction and the one across it.`),
          slider('view', 'square', 'Average over squares of', { min: 1, max: 10, step: 1, hint: 'In units of the cell size. At 1 every cell has its own bar.' }),
        ],
        shearMode(app.scene) !== 'none' && checkbox('view', 'withShear', 'Add the shear of the box to flow and velocities'),
        slider('view', 'memory', 'Average over a time of', { min: 0.5, max: 50, step: 0.5, hint: 'For the flow, the rates, spreading and rotation.' })),
      section('Graph on the picture',
        select('view', 'graph', 'Show', [['none', 'None'], ...Object.entries(GRAPHS).filter(([key, g]) => !g.needs || g.needs(app) || key === app.scene.view.graph).map(([key, g]) => [key, g.label])])),
    );
  }

  // -------------------------------------------------------------- Analysis
  function analysis(panel) {
    const status = (read) => () => (app.frame ? read(app.frame.status, app.frame) : NaN);
    panel.append(h('section', { class: 'panel-section' }, h('h2', {}, 'Now'), metrics(app, [
      ['Cells', status((s) => String(s.cells))],
      ['Active cells', status(() => String(app.viewer.geometry.c.cellType.filter((type, k) => type && !app.viewer.geometry.c.cellKind[k]).length))],
      ['Wounds', status((s) => String(s.wounds))],
      ['Mean area ⟨<i>A</i>⟩', status((s) => s.meanArea)],
      ['Mean shape index', status((s, f) => f.meanShape.toFixed(3))],
      ['Energy per cell', status((s) => s.energy / s.cells)],
      ['T1s, lasting', status((s) => String(s.lastingFlips))],
      ['T1s, all flips', status((s) => String(s.flips))],
      ['Folded cells', status((s) => String(s.folded))],
    ]), h('p', { class: 'help-text' }, 'A junction can flip back and forth while four cells almost meet in a point. Lasting T1s leave those out.')));

    if (shearMode(app.scene) !== 'none' || app.frame?.status.strain) {
      const mode = shearMode(app.scene), sheared = (read) => status((s) => (s.sheared.ready ? read(s.sheared) : '—'));
      const flowing = (read) => () => {
        const found = app.shear.yieldStress();
        return found ? read(found) : '—';
      };
      panel.append(h('section', { class: 'panel-section' }, h('h2', {}, 'Shear'), metrics(app, [
        ['Strain <i>γ</i>', sheared((s) => s.strain.toFixed(4))],
        ['Shear stress', sheared((s) => s.stress)],
        ...(mode === 'oscillating' ? [
          ['Angular frequency <i>ω</i>', status((s) => (2 * Math.PI) / s.sheared.period)],
          ['Storage modulus <i>G</i>′', sheared((s) => (s.cycle ? s.storage : '—'))],
          ['Loss modulus <i>G</i>″', sheared((s) => (s.cycle ? s.loss : '—'))],
          ['Change since the last cycle', sheared((s) => (s.cycle > 1 ? `${format(100 * s.change, 2)}%` : '—'))],
        ] : mode === 'none' ? [] : [['Mean stress beyond <i>γ</i> = 2', flowing((f) => f.mean)]]),
        ...(mode === 'quasistatic' ? [['Iterations to the last state', sheared((s) => String(s.iterations))], ['States not quite at rest', status((s) => String(s.sheared.givenUp))]] : []),
      ]), mode === 'oscillating' && h('p', { class: 'help-text' }, 'The moduli are those of the last full cycle. They count once they no longer change from cycle to cycle.'),
      mode === 'quasistatic' && h('p', { class: 'help-text' }, 'Very soft tissues can take too long to come to rest. The run then goes on with the next step.')));
    }

    const { view } = app.scene, ordered = showsOrder(view);
    panel.append(h('section', { class: 'panel-section' }, h('h2', {}, 'Order of the cell shapes'),
      ...(ordered ? [
        metrics(app, PS.map((p, i) => [`${P_NAMES[p][0].toUpperCase()}${P_NAMES[p].slice(1)}, <i>q</i><sub>${p}</sub>`, () => {
          const now = app.frame?.orders;
          return now?.n ? `${now.mean[i].toFixed(3)} ± ${now.deviation[i].toFixed(3)}` : '—';
        }])),
        h('p', { class: 'help-text' }, 'Mean and standard deviation over all cells and all times since the start of the measurement. The distribution below and the averages over circles start at the same time.'),
        h('div', { class: 'action-row action-row--single' }, button('Start measuring from now', () => app.measureAgain())),
      ] : [
        h('p', { class: 'help-text' }, 'How well the outline of a cell fits a line, a triangle, a square, a pentagon or a hexagon.'),
        h('div', { class: 'action-row action-row--single' }, button('Show it', () => {
          app.change('view', 'directors', true);
          app.sidebar.renderPanel();
        })),
      ])));

    // Filled at once, because no new frame comes while the run is paused
    const show = (element, refresh) => {
      app.shownGraphs.add({ element, refresh });
      refresh();
    };
    const bars = histogram(app);
    panel.append(h('section', { class: 'panel-section' },
      h('h2', {}, `Distribution: ${(shownQuantity(app.scene)?.label ?? 'nothing chosen').toLowerCase()}`),
      !shownQuantity(app.scene) ? h('p', { class: 'help-text' }, 'Colour the cells by a quantity on the Display tab to see how it is distributed.') : bars.element));
    show(bars.element, () => bars.fill());

    for (const [key, spec] of Object.entries(GRAPHS)) {
      if (key === 'barrier' && !app.t1.x.length && !app.t1.past.length) continue;
      if (key === 'wound' && !app.history.rows.some((row) => row.woundArea > 0)) continue;
      if (key === 'elongation' && app.scene.activity.zeta === 0) continue;
      if (spec.needs && !spec.needs(app)) continue;
      const graph = spec.make();
      panel.append(h('section', { class: 'panel-section' }, h('h2', {}, spec.label), graph.element, graphKey(spec),
        key === 'moduli' && h('p', { class: 'help-text' }, app.shear.theory() ? 'Points are measured, lines are the theory for a honeycomb. Grey points are from the settings before.' : 'Grey points are from the settings before.'),
        key === 'moduli' && sweepButton(),
        key === 'pair' && independence(),
        spec.about && h('p', { class: 'help-text' }, spec.about),
        key === 'rest' && restButton(),
        key === 'decay' && h('p', { class: 'help-text', html: 'If neighbours pointed in unrelated directions, the lines would fall like 1/<i>R</i>. For <i>p</i> = 3 and 5 they fall faster, because the two cells at a side cancel each other there.' }),
        key === 'msd' && h('div', { class: 'action-row action-row--single' }, button('Start measuring from now', () => app.measureAgain()))));
      show(graph.element, () => spec.fill(graph, app));
    }
  }

  // -------------------------------------------------------------- Numerics
  function numerics(panel) {
    const centres = movesCentres(app.scene);
    panel.append(
      section('Time',
        slider('dynamics', 'stepsPerFrame', 'Steps per frame', { min: 1, max: 100, step: 1, hint: 'How fast the simulation runs on screen.' }),
        slider('dynamics', 'dt', 'Time step Δ<i>t</i>', { min: 0.001, max: 0.05, step: 0.001, hint: 'Has to be shorter for stiffer or larger cells. The run stops if it is too long.' }),
        h('p', { class: 'help-text' }, 'Friction is on the Tissue tab.')),
      centres ? section('T1 transitions', h('p', { class: 'help-text' }, 'Nothing has to be set. A junction flips when its length reaches zero, because the cells then have other neighbours.')) : section('T1 transitions',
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
    const remarks = h('div', { class: 'help-text', role: 'status' });
    const { name } = app.partner;
    const forPartner = async (what) => {
      const list = await app.saveForPartner(what);
      remarks.replaceChildren(...(list.length ? [h('p', {}, `What will be different in ${name}:`), h('ul', {}, ...list.map((text) => h('li', {}, text)))] : []));
    };
    const scene = () => JSON.stringify({ ...app.scene, id: 'free' }, null, 2);
    const group = (title, text, ...children) => h('section', { class: 'panel-section' }, h('h2', {}, title),
      h('p', { class: 'panel-section__desc' }, text), h('div', { class: 'action-row' }, ...children));
    panel.append(
      group('Picture', 'The tissue as it is on screen, as a PNG file.', button('Save picture', () => app.savePicture())),
      group('Settings', 'All settings as a JSON file. Loading it makes the same tissue again. Cuts and other changes made by hand are not included.',
        button('Save settings', () => download('vertex-model-scene.json', scene(), 'application/json')), button('Load settings', () => input.click())),
      group('Data', 'Tables in CSV format: one row per cell as it is now, or one row per recorded instant. Tensors are averaged over the squares set on the Display tab.',
        button('Cells', () => app.saveCells()), button('Time series', () => app.saveHistory()), button('Tensors', () => app.saveTensors())),
      group(`Go on with ${name}`, `The ${movesCentres(app.scene) ? 'cell centres as they are' : 'tissue as it is'} now as a JSON file that ${name} reads, and a Python script that runs it in ${name} with the present settings. Keep both in one folder.`,
        button('Tissue', () => forPartner('tissue')), button('Run script', () => forPartner('script'))),
      remarks, input, message,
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
      h('h3', {}, 'Moving cell centres'),
      rich('p', 'In a periodic tissue the <b>centres of the cells</b> can move instead of the vertices. A cell is then the region that is closer to its centre than to any other, its <b>Voronoi polygon</b>. A vertex is the centre of the circle through the centres of its three cells. This is the <b>active vertex model</b>, also called the self-propelled Voronoi model.'),
      rich('p', '<i>ζ</i> d<b>r</b><sub><i>c</i></sub>/d<i>t</i> = −∂<i>E</i>/∂<b>r</b><sub><i>c</i></sub> + push + noise', { class: 'equation' }),
      rich('p', 'The energy is the same as above. The force on a centre collects the forces on the vertices around it, each weighted by how much this vertex moves with the centre. A push acts on the centre directly, and <i>ζ</i> is the friction of a whole cell. Cells change neighbours by themselves: a junction flips when its length reaches zero.'),
      h('h3', {}, 'Friction'),
      rich('p', 'Above, every vertex rubs against a surface that does not move. A flow then fades away close to where it is driven. In many tissues cells rub mostly against <b>each other</b>, and one that moves drags its neighbours along. The velocities <b>v</b> of all vertices are then coupled:'),
      rich('p', '<i>ζ</i> <b>v</b><sub><i>i</i></sub> + Σ<sub>pairs of cells</sub> <i>ζ</i><sub>c</sub> (<b>V</b> − <b>V</b>′) + Σ<sub>junctions</sub> <i>ζ</i><sub>s</sub> (<b>v</b><sub><i>i</i></sub> − <b>v</b><sub><i>j</i></sub>) + Σ<sub>cells</sub> <i>η</i> (<b>v</b><sub><i>i</i></sub> − <b>V</b>) = <b>F</b><sub><i>i</i></sub>', { class: 'equation' }),
      rich('p', 'The velocity <b>V</b> of a cell is the mean over its <i>n</i> vertices. The terms with <b>V</b> are shared by these vertices, each with the weight 1/<i>n</i>. The engine solves these equations in every step. Without a surface, the forces of this <b>wet</b> friction add up to zero, and flows can reach across the whole tissue. It also causes a stress in the cells, the viscous stress.'),
      h('h3', {}, 'Shear'),
      rich('p', 'A periodic tissue can be sheared: a point at height <i>y</i> moves by <i>γ</i><i>y</i> along <i>x</i>. The box then repeats itself along (<i>L<sub>x</sub></i>, 0) and (<i>γL<sub>y</sub></i>, <i>L<sub>y</sub></i>), so the copies above and below slide past. A cell that leaves at the top comes back at the bottom, further along. These are <b>Lees–Edwards</b> boundary conditions.'),
      rich('p', 'In each time step all vertices are first moved along with the box. Then they respond to the forces. Friction with the surface is therefore friction with a surface that is sheared as well. The <b>shear stress</b> <i>σ</i> is the mean over all cells by area. Without friction between cells, it is the change of the energy with the strain, per area.'),
      h('h3', {}, 'Self-propulsion'),
      rich('p', `Cells can crawl over the surface they sit on. Each cell has a direction <b>n</b> and pushes itself along it with a force <i>f</i> <b>n</b>, shared equally by its vertices. A vertex feels the pushes of all cells around it.`),
      rich('p', `<i>f</i> = 2<i>ζ</i>${v0}, because a tissue has two vertices for every cell. With wet friction <i>f</i> = 2${v0}. If the cell centres move, <i>f</i> = <i>ζ</i>${v0}. The angle of <b>n</b> diffuses with the constant ${Dr}. The push does not come from an energy: it is work done by the cells.`),
      h('h3', {}, 'Active stress'),
      rich('p', 'Cells can also pull or push on their neighbours along an axis of their own. The axis follows from the sides of the cell. With <b>t</b> for the direction of a side and <i>w</i> for its weight,'),
      rich('p', '<b>Q</b> = Σ<sub>sides</sub> <i>w</i> <b>t</b>⊗<b>t</b> / Σ<sub>sides</sub> <i>w</i> − ½ <b>1</b>', { class: 'equation' }),
      rich('p', 'The weight is the length of the side, its myosin, or the product of both. The cell then carries the stress −<i>ζ</i><b>Q</b>. For <i>ζ</i> &lt; 0 it contracts along its axis, and for <i>ζ</i> &gt; 0 it extends. Each side passes the stress on to the two vertices at its ends.'),
      h('h3', {}, 'Myosin'),
      rich('p', 'Every cell has its own myosin <i>m</i> on its side of each junction, between 0 and 1. With the feedback on, it follows the stress:'),
      rich('p', 'd<i>m</i>/d<i>t</i> = [ (<b>t</b>·<b>n</b>)² − <i>m</i> ] / <i>τ</i>', { class: 'equation' }),
      rich('p', 'Here <b>n</b> is the direction of the strongest tension, found from the stress averaged over the cell and the active cells around it. With wet friction you can choose whether the viscous stress is part of it. After a T1 the new sides start with the myosin that fits the stress of their cell.'),
      h('h3', {}, 'Flow and deformation'),
      rich('p', 'Cells jiggle much faster than the tissue flows. The flow is therefore an average over time and over the cells nearby.'),
      rich('p', 'To measure deformation, the centres of neighbouring cells are joined by links <b>ℓ</b>. The mean <b>M</b> = ⟨<b>ℓ</b>⊗<b>ℓ</b>⟩ describes how long links are in each direction, and ½ log <b>M</b> gives the strain of the cells. Links that stretch or turn tell how fast the tissue deforms. Links that appear or disappear tell how much of this is due to rearrangements.'),
      h('h3', {}, 'Order of the cell shapes'),
      rich('p', 'How much does a cell look like a hexagon, and which way does it point? Take the normals of its outline, weight each by the length of its side, and ask how well they repeat after 1/<i>p</i> of a full turn:'),
      rich('p', '<i>ψ<sub>p</sub></i> = Σ<sub>sides</sub> <i>ℓ</i> e<sup>i<i>pθ</i></sup> / Σ<sub>sides</sub> <i>ℓ</i>,&emsp;<i>q<sub>p</sub></i> = |<i>ψ<sub>p</sub></i>|', { class: 'equation' }),
      rich('p', 'Here <i>ℓ</i> is the length of a side and <i>θ</i> the angle of its normal. These numbers are the irreducible parts of <b>Minkowski tensors</b>. The strength <i>q<sub>p</sub></i> lies between 0 and 1. A regular polygon with <i>p</i> sides has <i>q<sub>p</sub></i> = 1, and its star points to its corners. For <i>p</i> = 2 the star is a line along the longer direction of the cell. No cell can reach <i>q</i><sub>2</sub> = 1, because it would have no area. A small change of the outline changes these numbers only a little, even if a side appears or disappears.'),
      rich('p', 'The average <i>Q<sub>p</sub></i> over a circle takes the directions into account: neighbours that point in different directions cancel.'),
      h('h3', {}, 'Tension and pressure'),
      rich('p', `Each of the two cells next to a junction pulls on it with 2${kP}(<i>P</i> − <i>P</i><sub>0</sub>). The junction tension is the sum. It is positive if the junction pulls its ends together. The active stress is not part of it. Pressure is positive if a cell pushes outwards.`),
    ));
    panel.append(sources('About vertex models', ['farhadifar2007', 'fletcher2014', 'alt2017', 'lin2023', 'sknepnek2023', 'graner2008', 'happel2025']));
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
      h('p', {}, 'The equations of wet friction are solved with ', h('a', { href: 'https://eigen.tuxfamily.org', target: '_blank', rel: 'noopener' }, 'Eigen'), ', which is under the Mozilla Public License 2.0.'),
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
