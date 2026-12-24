const at = (p0) => ({ label: `Run it at p₀ = ${p0}`, run: (app) => app.runT1(p0) });

export default {
  id: 't1',
  label: 'Anatomy of a T1',
  scene: {
    tissue: { cells: 64, relax: 20, seed: 3, settle: true },
    mechanics: { p0: 3.5 },
    dynamics: { dt: 0.02, noise: 0, stepsPerFrame: 3 },
    view: { cells: 'plain', graph: 'barrier' },
  },
  open: (app) => app.t1.startAnywhere({ zoom: true }),
  guide: {
    intro: 'Cells in a sheet change neighbours one junction at a time. The elementary step is the <b>T1 transition</b>. Here one junction is pushed through it slowly, so you can see each stage and what it costs.',
    sections: [
      {
        title: 'What happens',
        list: [
          'Two cells (blue) share the marked junction. The two cells at its ends (orange) do not touch.',
          'The junction is made shorter at a steady pace. All other vertices move freely.',
          'When it is almost gone, it turns by 90°. Now the orange cells touch, and the blue ones have lost contact.',
          'The new junction grows until it stops pushing outwards. Then it is let go.',
        ],
      },
      {
        title: 'Try it',
        body: ['Press <b>Run</b>. Then repeat the experiment in tissues with other values of <i>p</i><sub>0</sub>. The last few curves stay in the graph.'],
        tries: [at(3.4), at(3.6), at(3.9)],
      },
      {
        title: 'The energy barrier',
        body: [
          'The graph shows the energy of the whole tissue against the length of the junction, counted as negative before the flip. For small <i>p</i><sub>0</sub> the energy climbs to a sharp peak at the flip. That is the barrier a T1 has to cross. Without noise or activity a tissue cannot cross it, which is why it is rigid.',
          'At <i>p</i><sub>0</sub> = 3.9 the barrier has all but vanished. Neighbours can change freely, and the tissue flows.',
        ],
      },
      {
        title: 'Questions',
        list: [
          'Is the energy after the flip the same as before? Does the tissue gain or lose by this T1?',
          'Try other junctions: reset with another seed on the <b>Tissue</b> tab. How much does the barrier vary?',
          'What happens to a cell that loses a side? How many can it lose?',
        ],
      },
      {
        title: 'How the code flips a junction',
        body: ['A junction flips when it is shorter than a set length (3% of the cell size by default) and is then a little longer, so that it does not flip straight back. Both lengths are on the <b>Numerics</b> tab. No vertex with four junctions is ever made.'],
      },
    ],
    references: ['bi2014', 'bi2015', 'fletcher2014'],
  },
};
