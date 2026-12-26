const fromStart = async (app) => {
  await app.reset();
  await app.run();
};
const compare = (p0, name) => ({ label: `p₀ = ${p0}, ${name}`, set: { 'mechanics.p0': p0 }, run: fromStart });

export default {
  id: 'yielding',
  label: 'Large shear and yielding',
  scene: {
    tissue: { cells: 400, relax: 5, seed: 1, settle: true },
    mechanics: { p0: 3.7, kA: 0, kP: 1 },
    shear: { mode: 'quasistatic', step: 0.005 },
    dynamics: { dt: 0.01, stepsPerFrame: 200 },
    view: { cells: 'plain', junctions: 'tension', lineWidth: 1.4, graph: 'stress' },
  },
  guide: {
    intro: 'How far can a tissue be sheared before it gives way? A rigid tissue first gets stiffer and then flows. A soft one does not resist at all until it has been sheared far enough.',
    sections: [
      {
        title: 'What you see',
        body: [
          'The strain goes up in small steps. After each step the tissue comes to rest, as if the shear was infinitely slow. Red junctions are under tension. In a sheared tissue they line up into chains that carry the stress.',
          'The graph shows the shear stress of these states at rest. A strain of 1 means that the upper edge of the box has moved by the height of the box.',
        ],
      },
      {
        title: 'Try it',
        body: ['Press <b>Run</b> and wait until the strain is well above 2. Then compare with other tissues. The last few curves stay in the graph.'],
        tries: [compare(3.6, 'rigid'), compare(3.9, 'soft'), compare(4.1, 'fluid')],
      },
      {
        title: 'What to look for',
        list: [
          'At first the curve bends <b>upwards</b>. Junctions turn into the direction of the strain and carry more and more tension. The tissue gets stiffer the more it is sheared.',
          'Further on, the curve is jagged. Stress builds up slowly and is released all at once when cells change neighbours. One T1 can set off others, like an avalanche.',
          'Beyond a strain of 2 the stress goes up and down around a constant value, the <b>yield stress</b>. The tissue flows. The <b>Analysis</b> tab shows the mean.',
          'With <i>p</i><sub>0</sub> = 3.9 there is no stress at first. The cells have enough perimeter to be deformed at no cost. Only once it is used up does the tissue become rigid: shear makes a solid out of a fluid.',
          'The yield stress goes down with <i>p</i><sub>0</sub> and vanishes at about 4.03.',
        ],
      },
      {
        title: 'Shear that takes time',
        body: ['In reality shear has a rate. If it is fast, cells cannot keep up, and the stress is higher.'],
        tries: [
          { label: 'At a rate of 0.05', set: { 'shear.mode': 'steady', 'shear.rate': 0.05, 'dynamics.stepsPerFrame': 20 }, run: fromStart },
          { label: 'At a rate of 0.5', set: { 'shear.mode': 'steady', 'shear.rate': 0.5, 'dynamics.stepsPerFrame': 5 }, run: fromStart },
          { label: 'Step by step again', set: { 'shear.mode': 'quasistatic', 'dynamics.stepsPerFrame': 200 }, run: fromStart },
        ],
      },
      {
        title: 'Questions',
        list: [
          'Show the flow of the tissue on the <b>Display</b> tab. It is the motion on top of the shear of the box. What does it look like at the moment when the stress drops?',
          'Show bars for the strain of the cells. In which direction do they point, and how does this change once the tissue flows?',
          'Here the area costs nothing, <i>k</i><sub>A</sub> = 0. Set it to 1. Does the yield stress change?',
        ],
      },
    ],
    references: ['huang2022', 'nguyen2025', 'hertaeg2024'],
  },
};
