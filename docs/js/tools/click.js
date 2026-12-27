// Tools that need nothing but a click on a cell or a junction.

import { movesCentres } from '../scene.js';

/** A tool that acts on the junction under the pointer. find(p) returns its place, act(id) does the work. */
function onJunction(app, { find = (p) => p.junction, act, ...rest }) {
  return {
    ...rest,
    click(p) {
      const j = find(p);
      if (j >= 0) act(app.viewer.geometry.c.junctionId[j]);
      else app.notice(rest.miss);
    },
    paint(ink, viewer, p) {
      const j = p ? find(p) : -1;
      if (j < 0) return;
      viewer.traceJunction(j);
      ink.lineCap = 'round';
      ink.strokeStyle = viewer.theme.paper(0.95);
      ink.lineWidth = 9;
      ink.stroke();
      ink.strokeStyle = viewer.theme.ember(1);
      ink.lineWidth = 5;
      ink.stroke();
    },
  };
}

/** Change the preferred area of a cell. */
export function grow(app) {
  return {
    id: 'grow', icon: 'grow', label: 'Grow or shrink', key: 'g',
    help: 'Click a cell to make it grow. Hold Shift to make it shrink. How much is set on the Tissue tab.',
    click(p) {
      const { c } = app.viewer.geometry, { step } = app.scene.growth;
      if (p.cell >= 0 && c.cellKind[p.cell] === 0) app.edit('resize', { cells: [c.cellId[p.cell]], factor: p.shift ? 1 / step : step });
    },
    paint(ink, viewer, p) {
      if (!(p?.cell >= 0) || viewer.geometry.c.cellKind[p.cell] !== 0) return;
      viewer.traceCells([p.cell]);
      ink.fillStyle = viewer.theme.ember(0.32);
      ink.fill();
    },
  };
}

/** Take away the junction between two cells, so that they become one. */
export const fuse = (app) => onJunction(app, {
  id: 'fuse', icon: 'fuse', label: 'Fuse two cells', key: 'u',
  help: 'Click the junction between two cells. It disappears, and they become one cell. This cell keeps the membrane of both, so it is floppier than the others.',
  miss: 'Click on a junction.',
  available: () => (movesCentres(app.scene) ? 'Every cell is made from one centre here, so two cells cannot become one.' : ''),
  act: (junction) => app.edit('fuse', { junction }),
});

/** Push a junction through a T1. */
export const flip = (app) => onJunction(app, {
  id: 'flip', icon: 'flip', label: 'Flip a junction (T1)', key: 'f',
  help: 'Click a junction to push it through a T1 while the simulation runs.',
  miss: 'Click on a junction.',
  available: () => (movesCentres(app.scene) ? 'Junctions follow from the cell centres here, so they cannot be pushed. They flip by themselves.' : ''),
  act: (junction) => app.flip(junction),
});

/** Attach a new cell to the edge of an open tissue. */
export const add = (app) => onJunction(app, {
  id: 'add', icon: 'add', label: 'Add a cell', key: 'a',
  help: 'Click next to the edge of the tissue to attach a new cell there.',
  miss: 'Click closer to the edge of the tissue.',
  available: () => (app.scene.tissue.boundary === 'periodic' ? 'A periodic tissue has no edge where a cell could be added. Divide cells instead.' : ''),
  find: (p) => app.viewer.geometry.edgeJunctionAt(p.x, p.y, 1.2 * app.frame.status.cellSize),
  act: (junction) => app.edit('add', { junction }),
});
