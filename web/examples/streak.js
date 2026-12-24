const SETTINGS = {
  tissue: { boundary: 'open', shape: 'disc', cells: 2000, relax: 5, seed: 11 },
  mechanics: { A0: 1, p0: 4, kA: 1, kP: 0.1, holdOutline: true },
  activity: { v0: 0, zeta: -1, axis: 'myosin', which: 'crescent', outer: 0.75, inner: 0.9, separation: 0.34 },
  myosin: { feedback: true, tau: 20, shells: 2, start: 'x' },
  dynamics: { dt: 0.05, noise: 0, stepsPerFrame: 20 },
  wet: { enabled: false, contact: 1, side: 0, shape: 3, surface: 0, inMyosin: true },
  flips: { enabled: true, minLength: 0.03, newLength: 0.045 },
};

/** Start from the crescent with the settings of the example, except for these, and run. */
const from = (label, changes = {}) => ({
  label,
  run: async (app) => {
    for (const [group, values] of Object.entries(SETTINGS)) Object.assign(app.scene[group], values, changes[group]);
    if (await app.build()) await app.run();
  },
});

export default {
  id: 'streak',
  label: 'Forming a streak',
  scene: { ...SETTINGS, view: { cells: 'type', junctions: 'plain', arrows: 'none', flow: 'arrows', graph: 'elongation', lineWidth: 0.6 } },
  guide: {
    intro: 'Early in the life of a chick embryo, cells that lie in a crescent near its edge gather into a narrow streak that points towards the centre. Nobody leads them. Here is a way in which this can happen: every cell pulls along the axis of its own myosin, and the myosin follows the stress.',
    sections: [
      {
        title: 'What you see',
        list: [
          'A disc of 2000 cells. Its outline is held in place.',
          'The orange cells in the crescent are active. They contract along an axis that is set by the myosin on their junctions. All other cells are passive.',
          'At the start the myosin sits on the junctions that run from left to right, so this is the direction in which the cells pull.',
          'The arrows show how the tissue flows: the velocity of the cells, averaged over a few neighbours and a short time.',
        ],
      },
      {
        title: 'Try it',
        body: ['Press <b>Run</b>. It takes about 1000 time units until the streak is there, which is a minute or two on a normal computer. Then leave out one ingredient at a time.'],
        tries: [
          from('All ingredients'),
          from('No feedback on myosin', { myosin: { feedback: false } }),
          from('No T1s', { flips: { enabled: false } }),
          from('Cells that extend', { activity: { zeta: 0.6 } }),
        ],
      },
      {
        title: 'What to look for',
        list: [
          'Cells flow in from the left and from the right and leave upwards and downwards. This is called <b>convergence and extension</b>. The crescent gets shorter in one direction and longer in the other.',
          '<b>No feedback.</b> The cells pull just as hard, but as they turn and change neighbours their myosin ends up on junctions that point anywhere. They pull against each other. The crescent frays, but it stays where it is.',
          '<b>No T1s.</b> The crescent gets a little shorter and stops. As long as the cells keep their neighbours, the tissue behaves like a solid.',
          '<b>Cells that extend.</b> The active stress has the opposite sign and is a little weaker. The cells push along their axis instead of pulling. The crescent frays here too, and there is no streak.',
        ],
      },
      {
        title: 'Why the feedback matters',
        body: [
          'Myosin gathers on junctions that lie along the direction of the strongest tension. The cells pull from left to right, so this is where the tension is, and so the myosin stays on junctions that run from left to right, no matter how often the cells change places. The pattern keeps itself up.',
          'A junction with much myosin shrinks until it flips. The new junction is perpendicular to the old one. Each such T1 makes the tissue a little shorter from left to right and a little longer from top to bottom.',
          'Every cell averages the stress over its neighbourhood. This helps neighbours to agree on a direction.',
        ],
      },
      {
        title: 'Cells that drag each other along',
        body: [
          'In the embryo two large whirls reach across the whole disc. So far the flow fades away close to the streak, because every vertex rubs against a surface that does not move. Now let the cells rub only against each other.',
        ],
        tries: [from('Friction between cells', { tissue: { seed: 3 }, dynamics: { dt: 0.1, stepsPerFrame: 4 }, wet: { enabled: true } })],
        list: [
          'Look at the arrows. The cells flow up through the middle of the disc and come back down along both sides: two whirls, one on each side of the streak.',
          'The streak forms three to four times faster than before, within about 300 time units. No surface holds it in its place. In some tissues it therefore bends or leans to one side. Try the seed 11.',
          'Give the cells some friction with the surface too (<b>Tissue</b> tab, Friction). The whirls get smaller. How much is needed until they are gone?',
        ],
      },
      {
        title: 'Change of shape or change of neighbours?',
        body: [
          'A tissue can get longer because each of its cells does, or because the cells change neighbours. Both can be told apart by following the links between the centres of neighbouring cells. The graph shows how much longer the active region has become, and the two parts that this is made of. A value of 0.5 means that it is 1.65 times as long and 1/1.65 times as wide.',
          'Here nearly all of it comes from cells that change neighbours. The cells themselves keep their shape.',
        ],
        tries: [
          { label: 'Show myosin', set: { 'view.cells': 'plain', 'view.junctions': 'myosin', 'view.lineWidth': 1, 'view.flow': 'none', 'view.tensors': 'none' } },
          { label: 'Show the stress', set: { 'view.cells': 'plain', 'view.junctions': 'plain', 'view.lineWidth': 0.4, 'view.flow': 'none', 'view.tensors': 'stress' } },
          { label: 'Show the deformation', set: { 'view.cells': 'plain', 'view.junctions': 'plain', 'view.lineWidth': 0.4, 'view.flow': 'none', 'view.tensors': 'rate' } },
          { label: 'Show the flow', set: { 'view.cells': 'type', 'view.junctions': 'plain', 'view.lineWidth': 0.6, 'view.flow': 'arrows', 'view.tensors': 'none' } },
        ],
      },
      {
        title: 'Questions',
        list: [
          'Give all junctions the same myosin at the start (<b>Tissue</b> tab, Myosin). Does a streak still form? Does it point to the centre?',
          'Take another seed. The streak is not always straight, and sometimes a few cells are left behind. Where, and why there?',
          'Let every cell follow only its own stress: set the number of neighbour shells to 0.',
          'Let the axis come from the shape of the cells. Why does hardly anything happen now?',
          'Set <i>p</i><sub>0</sub> to 3.7. What does a stiffer tissue do to the streak?',
          'Draw your own region. Select cells with the lasso, and press <b>Make active</b> or <b>Make passive</b>.',
        ],
      },
      {
        title: 'What is missing',
        body: ['Cells of a real streak leave the sheet and move below it. The embryo also grows, and its edge pulls outwards. None of this is part of the model here.'],
      },
    ],
    references: ['rozbicki2015', 'serra2023', 'sknepnek2023', 'lin2023', 'graner2008'],
  },
};
