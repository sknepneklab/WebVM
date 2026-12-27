// The state of the page and everything that can be done to it.
//
// The scene holds all settings, and the worker holds the tissue. A change of a
// setting goes through change(), which updates the scene and tells whoever
// needs to know. Parts of the page listen with on().

import { EXAMPLES } from '../examples/index.js';
import { ajmRemarks, ajmScript, ajmTissue } from './ajm.js';
import { EngineClient } from './engine-client.js';
import { RestExperiment } from './experiments/rest.js';
import { ShearExperiment } from './experiments/shear.js';
import { T1Experiment } from './experiments/t1.js';
import { PS, showsOrder } from './order.js';
import { samosRemarks, samosScript, samosTissue } from './samos.js';
import { clone, defaultScene, movesCentres, readScene, shearMode, tissueOptions } from './scene.js';
import { $, download, h } from './ui/dom.js';
import { History } from './ui/graphs.js';
import { icon } from './ui/icons.js';
import { drawLegends } from './ui/legend.js';
import { Viewer } from './view/viewer.js';

export class App {
  constructor() {
    this.listeners = new Map();
    this.scene = defaultScene();
    this.frame = null;
    this.running = false;
    this.history = new History();
    this.pastRuns = [];
    this.measured = 'p0';                       // name of the run that is being measured
    this.selection = { cells: new Set(), junction: -1 };
    this.live = new Set();                      // functions that refresh numbers in the panels
    this.shownGraphs = new Set();
    this.tool = {};                             // the tool in use; see js/tools/index.js
    this.panning = false;
    this.viewer = new Viewer($('stage'), this);
    this.engine = new EngineClient({
      onFrame: (frame) => this.#receive(frame),
      onCrash: (message) => this.notice(message, true),
    });
    this.t1 = new T1Experiment(this);
    this.shear = new ShearExperiment(this);
    this.rest = new RestExperiment(this);
    this.viewer.painters.push((ink, viewer) => this.t1.paint(ink, viewer), (ink, viewer) => this.#paintSelection(ink, viewer),
      (ink, viewer) => this.#paintTool(ink, viewer));
    this.on('drawn', () => {
      this.engine.drawn();
      this.#refresh();
    });
  }

  on(event, listener) {
    if (!this.listeners.has(event)) this.listeners.set(event, []);
    this.listeners.get(event).push(listener);
  }

  emit(event, detail) {
    for (const listener of this.listeners.get(event) ?? []) listener(detail);
  }

  // ----------------------------------------------------------------- frames

  #receive(frame) {
    const fresh = frame.tissue !== this.frame?.tissue;
    this.frame = frame;
    if (fresh) {
      this.history.clear();
      this.select();
      this.emit('tissue');
    }
    const s = frame.status, { sheared } = s, atRest = shearMode(this.scene) === 'quasistatic' && sheared.ready;
    this.history.add({
      time: s.time, energy: (atRest ? sheared.energy : s.energy) / s.cells, shape: frame.meanShape, exchanges: s.lastingFlips / s.cells,
      msd: frame.msd / s.cellSize ** 2, woundArea: frame.woundArea / s.cellSize ** 2, flips: s.flips, cells: s.cells, wounds: s.wounds, area: s.meanArea,
      elongation: frame.elongation.total, byNeighbours: frame.elongation.rearranged, byShape: frame.elongation.cells,
      strain: sheared.strain, shearStress: sheared.stress, ...Object.fromEntries(PS.map((p, i) => [`q${p}`, frame.meanOrder[i]])),
    });
    this.#prune();
    this.viewer.show(frame);
    if (frame.stopped) {
      this.setRunning(false);
      this.notice(`The simulation has stopped. ${frame.stopped}`, true);
    }
    this.emit('frame', frame);
  }

  /** Forget selected cells and junctions that no longer exist. */
  #prune() {
    const { placeOfCell, placeOfJunction } = this.viewer.geometry;
    if (!this.frame.connectivity || !placeOfCell) return;
    const cells = new Set(this.frame.connectivity.cellId), junctions = this.frame.connectivity.junctionId;
    for (const id of this.selection.cells) if (!cells.has(id)) this.selection.cells.delete(id);
    if (this.selection.junction >= 0 && placeOfJunction && !junctions.includes(this.selection.junction)) this.selection.junction = -1;
  }

  /** Numbers and graphs are for reading, so a few times per second is enough. */
  #refresh(now = performance.now()) {
    if (this.running && now - (this.refreshed ?? 0) < 160) return;
    this.refreshed = now;
    for (const refresh of this.live) if (!refresh()) this.live.delete(refresh);
    for (const graph of this.shownGraphs) {
      if (graph.element.isConnected) {
        graph.used = true;
        graph.refresh();
      } else if (graph.used) this.shownGraphs.delete(graph);
    }
    this.emit('refresh');
  }

  // ---------------------------------------------------------------- running

  setRunning(running) {
    this.running = running;
    this.emit('running');
  }

  async run() {
    if (this.running) return;
    this.notice(null);
    this.setRunning(true);
    await this.engine.send('run');
  }

  async pause() {
    if (!this.running) return;
    this.setRunning(false);
    await this.engine.send('pause');
  }

  toggle() { return this.running ? this.pause() : this.run(); }

  async step() {
    this.setRunning(false);
    await this.try(() => this.engine.send('step', { steps: this.scene.dynamics.stepsPerFrame }));
  }

  /** Do something that can be refused, and show the reason if it is. Returns true on success. */
  async try(action) {
    try {
      this.notice(null);
      await action();
      return true;
    } catch (error) {
      this.notice(error.message, true);
      return false;
    }
  }

  // --------------------------------------------------------------- settings

  /** Why a setting does not go together with the present model or tissue; empty if it does. */
  #clash(group, key, value) {
    if (group === 'model' && value === 'centres') {
      if (this.scene.tissue.boundary !== 'periodic') return 'Cell centres can only move in a periodic tissue.';
      if (shearMode(this.scene) !== 'none' || this.frame?.status.strain) return 'Cell centres cannot take over a sheared tissue. Stop the shear and press Reset first.';
      if (this.frame?.status.wounds) return 'Cell centres cannot take over a tissue with wounds. Let them close, or press Reset first.';
    }
    if (movesCentres(this.scene) && ((group === 'shear' && key === 'mode' && value !== 'none') || (group === 'wet' && key === 'enabled' && value)))
      return `The active vertex model has no ${group === 'shear' ? 'shear' : 'friction between cells'} here. Let the vertices move instead of the cell centres.`;
    return '';
  }

  /** Change one setting. The panel is drawn again if other controls depend on it. Returns false if it is refused. */
  change(group, key, value) {
    const before = this.scene[group][key];
    if (before === value) return true;
    const clash = this.#clash(group, key, value);
    if (clash) {
      this.sidebar.renderPanel();
      this.notice(clash, true);
      return false;
    }
    this.#set(group, key, value, before);
    return true;
  }

  #set(group, key, value, before) {
    this.scene[group][key] = value;
    if (group === 'tissue') {
      if (key === 'boundary' || key === 'sizeBy') this.#matchSize(key);
      if (value === 'open') {
        this.scene.shear.mode = 'none';
        this.scene.model.moves = 'vertices';
      }
      if (key !== 'settle') this.reset();
      this.sidebar.renderPanel();
      return;
    }
    if (group === 'view') {
      this.show();
      if (['cells', 'junctions', 'flow', 'tensors', 'directors', 'p'].includes(key)) this.sidebar.renderPanel();
      if (key === 'graph') this.emit('graph');
      return;
    }
    if (group === 'model' && key === 'moves') {
      this.scene.wet.enabled = false;
      this.t1.stop();
    }
    this.#sendSettings();
    if (group === 'model' && key === 'moves') {
      this.sidebar.renderPanel();
      this.emit('model');
    }
    if (group === 'shear' && key === 'mode' && [before, value].includes('quasistatic')) this.history.clear();       // curves against time and against strain do not mix
    if (key === 'axis' || key === 'which' || (group === 'wet' && key === 'enabled') || (group === 'shear' && key === 'mode')) this.sidebar.renderPanel();
    if (group === 'model' || group === 'mechanics' || group === 'activity' || group === 'wet' || key === 'noise' || (group === 'shear' && (key === 'mode' || key === 'rate'))) {
      clearTimeout(this.remeasure);
      this.remeasure = setTimeout(() => this.measureAgain(), 300);
    }
  }

  /** When the way to set the size changes, start from the size the tissue has. */
  #matchSize() {
    const { tissue } = this.scene, s = this.frame?.status;
    if (!s) return;
    const area = s.cells * s.meanArea, disc = tissue.boundary === 'open' && tissue.shape === 'disc';
    const round = (v) => +v.toPrecision(4);
    if (tissue.boundary === 'periodic') tissue.cells = Math.max(tissue.cells, 25 * Math.max(tissue.aspect, 1 / tissue.aspect));
    if (tissue.sizeBy === 'box') {
      tissue.boxX = round(disc ? Math.sqrt((4 * area) / Math.PI) : Math.sqrt(area * tissue.aspect));
      tissue.boxY = round(Math.sqrt(area / tissue.aspect));
    } else {
      tissue.cellArea = round(s.meanArea);
      if (!disc) tissue.aspect = round(Math.min(5, Math.max(0.2, tissue.boxX / tissue.boxY)));
    }
  }

  /** Sliders can fire faster than the worker answers, so only the latest settings are sent. */
  #sendSettings() {
    this.unsent = true;
    this.sending ??= (async () => {
      while (this.unsent) {
        this.unsent = false;
        await this.try(() => this.engine.send('settings', clone(this.scene)));
        if (!this.unsent && this.frame && this.frame.moves !== this.scene.model.moves) {      // the engine has refused the other model
          this.scene.model.moves = this.frame.moves;
          this.sidebar.renderPanel();
          this.emit('model');
        }
      }
      this.sending = null;
    })();
  }

  /** Tell the worker which values the picture needs. */
  async show() {
    const { cells, junction } = this.selection;
    await this.engine.send('show', {
      ...Object.fromEntries(['cells', 'junctions', 'arrows', 'flow', 'tensors', 'square', 'memory', 'p', 'radius'].map((key) => [key, this.scene.view[key]])),
      order: showsOrder(this.scene.view),
      cell: cells.size === 1 ? [...cells][0] : -1, junction,
    });
    this.viewer.invalidate();
  }

  hold(held) {
    this.viewer.cellScale.held = this.viewer.junctionScale.held = held;
    this.viewer.invalidate();
  }

  // ----------------------------------------------------------------- tissue

  /** Make the tissue described by the scene. If that is refused, the old settings come back. */
  async build() {
    this.t1.stop();
    this.setRunning(false);
    const busy = setTimeout(() => this.notice('Relaxing the tissue …'), 250);
    try {
      await this.engine.send('create', { options: tissueOptions(this.scene.tissue), scene: clone(this.scene) });
      this.good = clone(this.scene.tissue);
      clearTimeout(busy);
      this.notice(null);
      this.measured = this.runName();
      this.pastRuns = [];
      return true;
    } catch (error) {
      clearTimeout(busy);
      if (this.good) this.scene.tissue = clone(this.good);
      this.notice(error.message, true);
      this.sidebar.renderPanel();
      return false;
    }
  }

  /** Start again from the same tissue, running if it was running. */
  async reset() {
    const running = this.running;
    if (!(await this.build())) return;
    await this.example?.open?.(this);
    if (running) await this.run();
  }

  async openExample(id) {
    const example = EXAMPLES.find((e) => e.id === id) ?? EXAMPLES[0];
    await this.loadScene({ format: 'vertex-model-scene', version: 1, ...example.scene, id: example.id, label: example.label });
    const url = new URL(location.href);
    if (example.id === 'free') url.searchParams.delete('example');
    else url.searchParams.set('example', example.id);
    history.replaceState(null, '', url);
  }

  async loadScene(source) {
    this.scene = readScene(source);
    this.example = EXAMPLES.find((e) => e.id === this.scene.id);
    this.t1.forget();
    this.shear.forget();
    this.rest.forget();
    this.good = null;
    this.emit('scene');
    await this.show();
    if (await this.build()) await this.try(async () => this.example?.open?.(this));
    this.sidebar.renderPanel();
  }

  /** One of the buttons in the guide. */
  async attempt({ set = {}, run }) {
    await this.try(async () => {
      for (const [path, value] of Object.entries(set)) {
        const [group, key] = path.split('.');
        if (!this.change(group, key, value)) return;
      }
      await this.sending;                          // run() needs the engine to have all settings
      await run?.(this);
    });
    this.sidebar.renderPanel();
  }

  // ------------------------------------------------------------ measurement

  /** The settings that make this run different from others. */
  runName() {
    const { mechanics: { p0 }, activity: { v0, Dr, zeta }, wet, shear } = this.scene, mode = shearMode(this.scene);
    return [`p₀ = ${p0}`, ...(movesCentres(this.scene) ? ['centres move'] : []), ...(mode === 'steady' ? [`rate ${shear.rate}`] : mode === 'quasistatic' ? ['at rest'] : []), ...(wet.enabled ? ['wet friction'] : []), ...(v0 > 0 ? [`v₀ = ${v0}`, `Dᵣ = ${Dr}`] : []), ...(zeta !== 0 ? [`ζ = ${zeta}`] : [])].join(', ');
  }

  /** Measure displacements from here on. The finished run stays in the graph. */
  async measureAgain({ settle = false } = {}) {
    clearTimeout(this.remeasure);
    const { x, y } = this.history.column('msd', this.frame?.markedAt), start = this.frame?.markedAt ?? 0;
    if (x.length > 10) this.pastRuns = [...this.pastRuns.filter((r) => r.name !== this.measured), { x: x.map((t) => t - start), y, name: this.measured }].slice(-3);
    this.measured = this.runName();
    if (settle) {
      const running = this.running;
      this.notice('Relaxing the tissue …');
      await this.engine.send('settle', { longest: 150 });
      this.notice(null);
      if (!running) await this.run();
    }
    await this.engine.send('mark');
  }

  async runT1(p0) {
    this.scene.mechanics.p0 = p0;
    if (!(await this.build())) return;
    await this.t1.startAnywhere({ zoom: true });
    await this.run();
  }

  // ---------------------------------------------------------- changes by hand

  /** Change the tissue. what is one of the changes known to the worker. Returns true if it was done. */
  async edit(what, payload) {
    let remark = '';
    const done = await this.try(async () => { remark = await this.engine.send('edit', { what, ...payload }); });
    if (!done) return false;
    for (const id of [...(payload.cells ?? []), ...(payload.lines ?? []).map((line) => line.cell)]) this.viewer.trails.delete(id);
    if (remark) this.notice(`Only a part of it could be done. ${remark}`);
    else if (!this.running && ['remove', 'resize'].includes(what)) this.notice('Press Run to see it happen.');
    else if (what === 'activate' && this.scene.activity.zeta === 0) this.notice('These cells will be active once the strength of the active stress is not zero. Set it on the Tissue tab.');
    this.show();
    return true;
  }

  /** Ids of the cells closest to the middle of the tissue. */
  cellsNearCentre(n) {
    const { c, centres } = this.viewer.geometry;
    return [...c.cellId].map((id, k) => [Math.hypot(centres[2 * k], centres[2 * k + 1]), id, c.cellKind[k]])
      .filter((entry) => entry[2] === 0).sort((x, y) => x[0] - y[0]).slice(0, n).map((entry) => entry[1]);
  }

  /** Push a junction through a T1. */
  async flip(junction) {
    if (await this.try(() => this.t1.start(junction)) && !this.running) await this.run();
  }

  /** Do something to everything that is selected. */
  async editSelection(what, options = {}) {
    const { junction } = this.selection, cells = this.selectedCells();
    if (junction >= 0) await (what === 'flip' ? this.flip(junction) : this.edit(what, { junction, ...options }));
    else if (cells.length && (await this.edit(what, { cells, ...options })) && what === 'remove') this.select();    // so that they can be seen leaving
  }

  /** Ids of the selected cells, without wounds. */
  selectedCells() {
    const { c, placeOfCell } = this.viewer.geometry;
    return [...this.selection.cells].filter((id) => c.cellKind[placeOfCell.get(id)] === 0);
  }

  /** Are all of these cells active? */
  allActive(ids) {
    const { c, placeOfCell } = this.viewer.geometry;
    return ids.every((id) => c.cellType[placeOfCell.get(id)] !== 0);
  }

  useTool(tool) {
    const reason = tool.available?.(this);
    if (reason) return this.notice(reason);
    this.tool.cancel?.();
    this.tool = tool;
    this.viewer.invalidate();
    this.emit('tool');
    this.#showCaption();
  }

  #paintTool(ink, viewer) {
    if (!this.tool.paint) return;
    const p = viewer.pointer && viewer.look(viewer.pointer.sx, viewer.pointer.sy);     // again, since the tissue may have moved
    ink.save();
    this.tool.paint(ink, viewer, this.panning ? null : p);
    ink.restore();
  }

  // -------------------------------------------------------------- selection

  select({ cells = [], junction = -1 } = {}) {
    this.selection = { cells: new Set(cells), junction };
    if (this.frame) this.show();
    this.emit('selection');
  }

  #paintSelection(ink, viewer) {
    const { cells, junction } = this.selection, { c, placeOfCell, placeOfJunction } = viewer.geometry;
    ink.save();
    ink.lineJoin = ink.lineCap = 'round';
    const leaving = [];
    c.cellLeaving.forEach((flag, k) => { if (flag) leaving.push(k); });
    if (leaving.length) {
      viewer.traceCells(leaving);
      ink.fillStyle = viewer.theme.danger(0.4);
      ink.fill();
      ink.strokeStyle = viewer.theme.danger(1);
      ink.lineWidth = 1.5;
      ink.setLineDash([3, 3]);
      ink.stroke();
      ink.setLineDash([]);
    }
    const places = [...cells].map((id) => placeOfCell.get(id)).filter((k) => k !== undefined);
    if (places.length) {
      viewer.traceCells(places);
      ink.fillStyle = viewer.theme.ember(0.28);
      ink.fill();
      ink.strokeStyle = viewer.theme.ember(1);
      ink.lineWidth = 2.5;
      ink.stroke();
    }
    if (placeOfJunction.has(junction)) {
      viewer.traceJunction(placeOfJunction.get(junction));
      ink.strokeStyle = viewer.theme.ember(1);
      ink.lineWidth = 5;
      ink.stroke();
    }
    ink.restore();
  }

  // --------------------------------------------------------------- messages

  /** A message over the picture; null takes it away. */
  notice(text, problem = false) {
    const box = $('notice');
    box.hidden = !text;
    box.classList.toggle('is-problem', problem);
    if (text) box.replaceChildren(h('span', {}, text), h('button', { type: 'button', class: 'notice__close', 'aria-label': 'Close message', onclick: () => this.notice(null) }, '×'));
  }

  /** What is happening in the picture. While there is nothing to say, the help of the tool in use stands there. */
  caption(title, text) {
    this.said = title ? { title, text } : null;
    this.#showCaption();
  }

  #showCaption() {
    const { title, text } = this.said ?? { title: this.tool.help && this.tool.label, text: this.tool.help }, box = $('caption');
    box.hidden = !title;
    if (title) box.replaceChildren(h('strong', {}, title), h('span', {}, text));
  }

  // ----------------------------------------------------------------- export

  fileName(what, extension) { return `vertex-model-${this.scene.id}-${what}-t${(this.frame?.status.time ?? 0).toFixed(1)}.${extension}`; }

  savePicture() {
    const picture = this.viewer.compose(), ink = picture.getContext('2d');
    drawLegends(ink, this, picture, this.viewer.ratio);
    picture.toBlob((blob) => download(this.fileName('picture', 'png'), blob), 'image/png');
  }

  async saveCells() {
    const table = await this.engine.send('table'), names = Object.keys(table);
    const rows = table.id.map((_, i) => names.map((name) => (Number.isNaN(table[name][i]) ? '' : table[name][i])).join(','));
    download(this.fileName('cells', 'csv'), `${[names.join(','), ...rows].join('\n')}\n`, 'text/csv');
  }

  /** The code that can go on with this tissue: AJM if the vertices move, SAMoS if the centres of the cells do. */
  get partner() {
    return movesCentres(this.scene) ? { name: 'SAMoS', id: 'samos', tissue: samosTissue, script: samosScript, remarks: samosRemarks }
      : { name: 'AJM', id: 'ajm', tissue: ajmTissue, script: ajmScript, remarks: ajmRemarks };
  }

  /** The tissue or the run script for this code. The run pauses, so that the two belong together. Returns what the code does differently. */
  async saveForPartner(what) {
    if (this.running) await this.pause();
    const { id, tissue, script, remarks: differences } = this.partner;
    const { state, status, changing } = await this.engine.send('state'), remarks = differences(this.scene, state, status, changing);
    const name = (part, extension) => `vertex-model-${this.scene.id}-${part}-t${status.time.toFixed(1)}.${extension}`;
    if (what === 'tissue') download(name(id, 'json'), JSON.stringify(tissue(state, status)), 'application/json');
    else download(name(`${id}-run`, 'py'), script(this.scene, state, status, name(id, 'json'), remarks), 'text/x-python');
    return remarks;
  }

  async saveTensors() {
    const rows = await this.engine.send('tensors', { square: this.scene.view.square });
    download(this.fileName('tensors', 'csv'), `${['tensor,x,y,xx,xy,yy', ...rows.map((row) => row.join(','))].join('\n')}\n`, 'text/csv');
  }

  saveHistory() {
    const rows = this.history.rows;
    if (!rows.length) return;
    const names = Object.keys(rows[0]);
    download(this.fileName('series', 'csv'), `${[names.join(','), ...rows.map((row) => names.map((n) => row[n]).join(','))].join('\n')}\n`, 'text/csv');
  }

  setTheme(theme) {
    document.documentElement.dataset.theme = theme;
    try { localStorage.setItem('vertexModelExplorer.theme', theme); } catch { /* storage can be switched off */ }
    $('themeToggleBtn').innerHTML = icon(theme === 'dark' ? 'theme-light' : 'theme-dark', 18);
    this.viewer.readTheme();
    this.#refresh();
  }
}
