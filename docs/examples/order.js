import { PS, P_NAMES } from '../js/order.js';

const q = (p) => `<i>q</i><sub>${p}</sub>`, Q = (p) => `<i>Q</i><sub>${p}</sub>`;
const tissue = (p0, v0, label) => ({ label, set: { 'mechanics.p0': p0, 'activity.v0': v0 }, run: (app) => app.measureAgain({ settle: true }) });
const circles = (radius, label) => ({ label, set: { 'view.radius': radius, 'view.graph': 'decay' } });

// The settings of the vertex model in Happel, Oberschelp et al. Its energy has a factor of one half.
export default {
  id: 'order',
  label: 'Order in the shapes of cells',
  scene: {
    tissue: { cells: 200, relax: 100, seed: 1, settle: true },
    mechanics: { p0: 3.5, kA: 0.5, kP: 0.5 },
    activity: { v0: 0.1, Dr: 0.05 },
    dynamics: { dt: 0.01, stepsPerFrame: 40 },
    view: { cells: 'plain', arrows: 'none', directors: true, p: 6, graph: 'density' },
  },
  guide: {
    intro: 'Cells in a tissue are not regular polygons, yet many of them look a little like one. How much, and which way do they point? Both can be read off the outline of a cell.',
    sections: [
      {
        title: 'What is measured',
        body: [
          'Every side of a cell has a normal, an arrow that points straight out. Turn a regular hexagon by a sixth of a full turn, and its normals are the same as before. For a square that takes a quarter turn, and for a triangle a third.',
          'The strength <i>q<sub>p</sub></i> says how well this works for a turn by 1/<i>p</i>. Long sides count for more than short ones. It is 1 for a regular polygon with <i>p</i> sides, and 0 if there is no such order at all.',
        ],
      },
      {
        title: 'What you see',
        body: ['The star in a cell has <i>p</i> legs that show which way the cell points. The clearer the star, the stronger the order. Point at a cell to read the numbers.'],
        tries: PS.map((p) => ({ label: `${p}, ${P_NAMES[p]}`, set: { 'view.p': p, 'view.directors': true } })),
        list: [
          'For <i>p</i> = 2 the star is a line. It lies along the longer direction of the cell.',
          'Every cell has all five kinds of order at the same time, some weak and some strong.',
        ],
      },
      {
        title: 'Soft cells that push',
        body: ['The graph shows how the five strengths are distributed over all cells. The cells push themselves as in the example <b>Crawling cells</b>. Let each tissue run for about 100 time units.'],
        tries: [tissue(3.5, 0.1, 'Stiff, weak push'), tissue(3.875, 0.4, 'Soft, strong push')],
        list: [
          `In the stiff tissue most cells are close to regular hexagons. The mean of ${q(6)} is between 0.7 and 0.9, and that of ${q(2)} is below 0.15.`,
          `Soft cells that push hard are longer and less regular. The mean of ${q(2)} rises to about 0.35, and that of ${q(6)} falls to about 0.5.`,
        ],
      },
      {
        title: 'Which order wins?',
        body: [
          `It is tempting to compare ${q(2)} with ${q(6)} and to call a tissue nematic or hexatic. But the two have different scales: a hexagon reaches ${q(6)} = 1, while ${q(2)} = 1 would be a cell without any area.`,
          'They also tell different things. In this graph every point is a cell:',
        ],
        tries: [{ label: 'Show q₆ against q₂', set: { 'view.graph': 'pair' } }, { label: 'Show the distribution', set: { 'view.graph': 'density' } }],
        list: [
          `In the soft tissue the points fill a wide cloud. Cells with the same ${q(2)} can have nearly any ${q(6)}.`,
          'The Analysis tab has a test for this, under the same graph: <b>Are they related?</b>',
        ],
      },
      {
        title: 'From cells to the tissue',
        body: ['Do neighbours point the same way? Average the order over all cells in a circle, directions included. If they differ, they cancel.'],
        tries: [circles(0, 'Single cells'), circles(4, 'Circles of 4 cell radii'), circles(8, 'Circles of 8 cell radii')],
        list: [
          'The larger the circles, the fainter the stars. The graph shows how fast the order fades.',
          `If neighbours had nothing to do with each other, the lines would fall like 1/<i>R</i>. In the stiff tissue ${Q(6)} falls more slowly, since hexagons that share a side line up.`,
          `The lines for ${Q(3)} and ${Q(5)} fall faster. The two cells at a side have opposite normals there, and for odd <i>p</i> these cancel. Only the sides along the rim of the circle are left.`,
        ],
      },
      {
        title: 'Under the microscope',
        body: [`The cells of this model have straight sides. Real cells are rounder, and that alone changes the numbers: for the same cells, ${q(6)} is larger if their outlines are replaced by polygons. So compare only numbers that were measured in the same way.`],
      },
      {
        title: 'Questions',
        list: [
          `Choose the hexagonal lattice on the <b>Tissue</b> tab and set <i>v</i><sub>0</sub> to 0. Which of the five strengths are zero, and why?`,
          `A regular triangle has ${q(3)} = 1. It also has ${q(6)} = 1. Can you see why? Is the same true the other way round?`,
          `Open the example <b>Large shear and yielding</b> and switch on the stars on the <b>Display</b> tab, with <i>p</i> = 2. What does the shear do to them?`,
        ],
      },
    ],
    references: ['happel2025', 'armengol2023', 'mickel2013'],
  },
};
