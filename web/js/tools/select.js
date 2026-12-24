// Selecting cells and junctions.

/** Move the picture by dragging, select by clicking. */
export function look(app) {
  return {
    id: 'look', icon: 'look', label: 'Select and move', key: 'v',
    click(p) {
      const { c } = app.viewer.geometry, chosen = app.selection.cells;
      if (p.shift && p.cell >= 0) {
        const cells = new Set(chosen), id = c.cellId[p.cell];
        if (!cells.delete(id)) cells.add(id);
        app.select({ cells });
      } else if (p.junction >= 0) app.select({ junction: c.junctionId[p.junction] });
      else if (p.cell >= 0) app.select({ cells: [c.cellId[p.cell]] });
      else app.select();
    },
  };
}

/** Select all cells inside a loop drawn by hand. */
export function lasso(app) {
  let curve = null, extend = false;
  const enclosed = () => (curve && curve.length > 2 ? app.viewer.geometry.cellsInside(curve) : []);
  return {
    id: 'lasso', icon: 'lasso', label: 'Select a region', key: 'l',
    help: 'Draw a loop around cells to select them. Hold Shift to add to the selection.',
    start(p) {
      curve = [[p.x, p.y]];
      extend = p.shift;
      return true;
    },
    drag(p) { curve.push([p.x, p.y]); },
    end() {
      const { cellId } = app.viewer.geometry.c, found = enclosed().map((k) => cellId[k]);
      app.select({ cells: extend ? [...app.selection.cells, ...found] : found });
      curve = null;
    },
    click(p) {
      curve = null;
      const { c } = app.viewer.geometry, id = p.cell >= 0 && c.cellKind[p.cell] === 0 ? c.cellId[p.cell] : null;
      if (id === null) app.select();
      else app.select({ cells: p.shift ? [...app.selection.cells, id] : [id] });
    },
    cancel() {
      const drawing = curve !== null;
      curve = null;
      return drawing;
    },
    paint(ink, viewer) {
      if (!curve || curve.length < 2) return;
      const inside = enclosed();
      if (inside.length) {
        viewer.traceCells(inside);
        ink.fillStyle = viewer.theme.ember(0.3);
        ink.fill();
      }
      ink.beginPath();
      curve.forEach(([x, y], i) => ink[i ? 'lineTo' : 'moveTo'](...viewer.camera.toScreen(x, y)));
      ink.closePath();
      ink.strokeStyle = viewer.theme.ink(0.9);
      ink.lineWidth = 1.5;
      ink.setLineDash([5, 4]);
      ink.stroke();
      ink.setLineDash([]);
    },
  };
}
