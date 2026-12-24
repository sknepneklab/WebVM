// The icon rail and the panel beside it. Follows WebABP's sidebar contract:
// one state object, the panel either fully open or closed, and a drawer over
// the picture when it is collapsed.

import { $, h } from './dom.js';
import { icon } from './icons.js';

const KEY = 'vertexModelExplorer.sidebar';
const WIDTH = { usual: 320, least: 270, most: 480 };

export class Sidebar {
  /** tabs: [{ id, label, icon, render(container) }] */
  constructor(tabs) {
    this.tabs = tabs;
    this.state = { collapsed: false, activeTab: tabs[0].id, drawerOpen: false, panelWidth: WIDTH.usual };
    try {
      const saved = JSON.parse(localStorage.getItem(KEY) ?? '{}');
      if (typeof saved.collapsed === 'boolean') this.state.collapsed = saved.collapsed;
      if (Number.isFinite(saved.panelWidth)) this.state.panelWidth = this.#clamp(saved.panelWidth);
    } catch { /* storage can be switched off */ }
    if (innerWidth < 900) this.state.collapsed = true;
    this.#listen();
    this.render();
  }

  #clamp(width) {
    return Math.round(Math.min(Math.max(width, WIDTH.least), WIDTH.most, Math.max(WIDTH.least, innerWidth * 0.45 - 88)));
  }

  #save() {
    try {
      localStorage.setItem(KEY, JSON.stringify({ collapsed: this.state.collapsed, panelWidth: this.state.panelWidth }));
    } catch { /* storage can be switched off */ }
  }

  open(id) {
    this.state.activeTab = id;
    if (this.state.collapsed) this.state.drawerOpen = true;
    this.render();
  }

  toggle() {
    this.state.collapsed = innerWidth < 700 || !this.state.collapsed;
    this.state.drawerOpen = false;
    this.#save();
    this.render();
  }

  closeDrawer() {
    if (!this.state.drawerOpen) return false;
    this.state.drawerOpen = false;
    this.render();
    return true;
  }

  render() {
    const { collapsed, activeTab, drawerOpen, panelWidth } = this.state;
    const app = $('app');
    app.classList.toggle('sidebar-collapsed', collapsed);
    app.classList.toggle('sidebar-expanded', !collapsed);
    app.classList.toggle('drawer-open', collapsed && drawerOpen);
    app.style.setProperty('--panel-width', `${panelWidth}px`);
    $('panelDrawer').hidden = !(collapsed && drawerOpen);
    const label = collapsed ? 'Show the side panel' : 'Hide the side panel';
    const button = (properties, name) => {
      const element = h('button', { class: 'nav-tab', ...properties }, h('span', { class: 'tab-icon', html: icon(name, 26) }));
      const place = () => {
        const rect = element.getBoundingClientRect();
        element.style.setProperty('--tooltip-y', `${rect.top + rect.height / 2}px`);
      };
      element.addEventListener('pointerenter', place);
      element.addEventListener('focus', place);
      return element;
    };
    const focused = document.activeElement?.id;
    $('tabNav').replaceChildren(
      button({ id: 'sidebarToggle', 'aria-label': label, 'data-tooltip': label, onclick: () => this.toggle() }, collapsed ? 'expand' : 'collapse'),
      ...this.tabs.map((tab) => {
        const shown = tab.id === activeTab && (!collapsed || drawerOpen);
        return button({
          id: `tab-${tab.id}`, role: 'tab', 'aria-label': tab.label, 'aria-selected': String(shown), 'data-tooltip': tab.label,
          onclick: () => this.open(tab.id),
        }, tab.icon);
      }),
    );
    for (const tab of this.tabs) $(`tab-${tab.id}`).classList.toggle('is-active', tab.id === activeTab && (!collapsed || drawerOpen));
    if (focused) $(focused)?.focus({ preventScroll: true });
    this.renderPanel();
  }

  /** Build the content of the active tab, keeping the scroll position if the tab has not changed. */
  renderPanel() {
    const { collapsed, activeTab, drawerOpen } = this.state;
    const tab = this.tabs.find((t) => t.id === activeTab);
    const container = collapsed ? $('drawerBody') : $('sidePanelBody');
    (collapsed ? $('sidePanelBody') : $('drawerBody')).replaceChildren();
    $('sidePanelTitle').textContent = $('drawerTitle').textContent = tab.label;
    const scroll = this.shown === activeTab ? container.scrollTop : 0;
    this.shown = activeTab;
    container.replaceChildren();
    if (!collapsed || drawerOpen) tab.render(container);
    container.scrollTop = scroll;
  }

  #listen() {
    $('drawerCloseBtn').onclick = () => this.closeDrawer();
    const handle = $('resizeHandle');
    let from = null;
    handle.addEventListener('pointerdown', (event) => {
      from = { x: event.clientX, width: this.state.panelWidth };
      handle.setPointerCapture(event.pointerId);
      document.body.classList.add('is-resizing-sidebar');
    });
    handle.addEventListener('pointermove', (event) => {
      if (!from) return;
      this.state.panelWidth = this.#clamp(from.width + event.clientX - from.x);
      $('app').style.setProperty('--panel-width', `${this.state.panelWidth}px`);
    });
    const stop = () => {
      if (!from) return;
      from = null;
      document.body.classList.remove('is-resizing-sidebar');
      this.#save();
    };
    handle.addEventListener('pointerup', stop);
    handle.addEventListener('pointercancel', stop);
    handle.addEventListener('keydown', (event) => {
      const change = { ArrowLeft: -16, ArrowRight: 16 }[event.key];
      if (!change) return;
      event.preventDefault();
      this.state.panelWidth = this.#clamp(this.state.panelWidth + change);
      this.#save();
      $('app').style.setProperty('--panel-width', `${this.state.panelWidth}px`);
    });
    addEventListener('resize', () => {
      const collapsed = innerWidth < 700 || this.state.collapsed;
      this.state.panelWidth = this.#clamp(this.state.panelWidth);
      if (collapsed !== this.state.collapsed) {
        this.state.collapsed = collapsed;
        this.render();
      } else $('app').style.setProperty('--panel-width', `${this.state.panelWidth}px`);
    });
  }
}
