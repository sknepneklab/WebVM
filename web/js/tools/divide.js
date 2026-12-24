// Dividing cells, across the long axis or along a line drawn by hand.

export function divide(app) {
  let from = null, to = null;
  const grow = () => app.scene.growth.daughtersGrow;

  /** Cells that the line runs through properly, not just touches. */
  const crossed = () => {
    const g = app.viewer.geometry, size = app.frame.status.cellSize;
    return g.cellsAlong(from.x, from.y, to.x, to.y, 0.04 * size).filter((part) => g.c.cellKind[part.k] === 0 && part.length > 0.4 * size);
  };
  const stroke = (ink, viewer) => {
    ink.strokeStyle = viewer.theme.ink(1);
    ink.lineWidth = 2;
    ink.setLineDash([6, 4]);
    ink.stroke();
    ink.setLineDash([]);
  };
  const mark = (ink, viewer, cells) => {
    if (!cells.length) return;
    viewer.traceCells(cells);
    ink.fillStyle = viewer.theme.ember(0.32);
    ink.fill();
  };

  return {
    id: 'divide', icon: 'divide', label: 'Divide', key: 'd',
    help: 'Click a cell to divide it across its long axis, or draw a line through one or more cells.',
    start(p) {
      from = to = p;
      return true;
    },
    drag(p) { to = p; },
    end(p) {
      to = p;
      const { cellId } = app.viewer.geometry.c, dx = to.x - from.x, dy = to.y - from.y;
      const lines = crossed().map(({ k, x, y }) => ({ cell: cellId[k], x, y, dx, dy }));
      from = null;
      if (lines.length) app.edit('divideAlong', { lines, grow: grow() });
      else app.notice('Draw the line right through a cell.');
    },
    click(p) {
      from = null;
      const { c } = app.viewer.geometry;
      if (p.cell >= 0 && c.cellKind[p.cell] === 0) app.edit('divide', { cells: [c.cellId[p.cell]], grow: grow() });
    },
    cancel() {
      const drawing = from !== null;
      from = null;
      return drawing;
    },
    paint(ink, viewer, p) {
      const g = viewer.geometry;
      if (from && from !== to) {
        mark(ink, viewer, crossed().map((part) => part.k));
        ink.beginPath();
        ink.moveTo(...viewer.camera.toScreen(from.x, from.y));
        ink.lineTo(...viewer.camera.toScreen(to.x, to.y));
        stroke(ink, viewer);
      } else if (p?.cell >= 0 && g.c.cellKind[p.cell] === 0) {
        mark(ink, viewer, [p.cell]);
        viewer.traceLine(...g.divisionLine(p.cell));
        stroke(ink, viewer);
      }
    },
  };
}
