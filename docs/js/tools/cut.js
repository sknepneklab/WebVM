// Taking cells out: at once, which leaves a wound, or gently, so that the neighbours close the gap.

import { movesCentres } from '../scene.js';

const isCell = (g, k) => k >= 0 && g.c.cellKind[k] === 0;

function mark(ink, viewer, cells) {
  if (!cells.length) return;
  viewer.traceCells(cells);
  ink.fillStyle = viewer.theme.danger(0.35);
  ink.fill();
  ink.strokeStyle = viewer.theme.danger(1);
  ink.lineWidth = 2;
  ink.stroke();
}

/** Laser ablation. A click destroys the cells on either side of a junction, or one cell; a line, all cells it crosses. */
export function cut(app) {
  let from = null, to = null;
  const crossed = () => {
    const g = app.viewer.geometry;
    return g.cellsAlong(from.x, from.y, to.x, to.y, 0.05 * app.frame.status.cellSize).map((part) => part.k).filter((k) => isCell(g, k));
  };
  return {
    id: 'cut', icon: 'cut', label: 'Cut (ablate)', key: 'c',
    help: 'Click a junction or a cell to destroy it, or draw a line across several cells. A cut leaves a wound.',
    available: () => (movesCentres(app.scene) ? 'The cells fill all space here, so there can be no wound. Remove cells instead: their neighbours close the gap.' : ''),
    start(p) {
      from = to = p;
      return true;
    },
    drag(p) { to = p; },
    end(p) {
      to = p;
      const { cellId } = app.viewer.geometry.c, cells = crossed().map((k) => cellId[k]);
      from = null;
      if (cells.length) app.edit('cut', { cells });
    },
    click(p) {
      from = null;
      const g = app.viewer.geometry;
      if (p.junction >= 0) app.edit('cut', { junction: g.c.junctionId[p.junction] });
      else if (isCell(g, p.cell)) app.edit('cut', { cells: [g.c.cellId[p.cell]] });
    },
    cancel() {
      const drawing = from !== null;
      from = null;
      return drawing;
    },
    paint(ink, viewer, p) {
      const g = viewer.geometry;
      if (from && from !== to) {
        mark(ink, viewer, crossed());
        ink.beginPath();
        ink.moveTo(...viewer.camera.toScreen(from.x, from.y));
        ink.lineTo(...viewer.camera.toScreen(to.x, to.y));
        ink.strokeStyle = viewer.theme.ink(1);
        ink.lineWidth = 2;
        ink.stroke();
      } else if (p?.junction >= 0) {
        mark(ink, viewer, [g.c.junctionCells[2 * p.junction], g.c.junctionCells[2 * p.junction + 1]].filter((k) => isCell(g, k)));
      } else if (p && isCell(g, p.cell)) mark(ink, viewer, [p.cell]);
    },
  };
}

/** Cells shrink and leave the tissue without a wound. Drag to choose several. */
export function remove(app) {
  let ids = null;
  const touch = (p) => {
    const g = app.viewer.geometry;
    if (isCell(g, p.cell)) ids.add(g.c.cellId[p.cell]);
  };
  return {
    id: 'remove', icon: 'remove', label: 'Remove', key: 'r',
    help: 'Click a cell, or drag over several. Each shrinks until its neighbours have closed the gap.',
    start(p) {
      ids = new Set();
      touch(p);
      return true;
    },
    drag: touch,
    end(p) {
      touch(p);
      const cells = [...ids];
      ids = null;
      if (cells.length) app.edit('remove', { cells });
    },
    click(p) {
      ids = null;
      const g = app.viewer.geometry;
      if (isCell(g, p.cell)) app.edit('remove', { cells: [g.c.cellId[p.cell]] });
    },
    cancel() {
      const choosing = ids !== null;
      ids = null;
      return choosing;
    },
    paint(ink, viewer, p) {
      const g = viewer.geometry;
      if (ids) mark(ink, viewer, [...ids].map((id) => g.placeOfCell.get(id)).filter((k) => k !== undefined));
      else if (p && isCell(g, p.cell)) mark(ink, viewer, [p.cell]);
    },
  };
}
