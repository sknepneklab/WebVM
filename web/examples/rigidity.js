const compare = (p0, name) => ({
  label: `p₀ = ${p0}, ${name}`,
  set: { 'mechanics.p0': p0 },
  run: (app) => app.measureAgain({ settle: true }),
});

export default {
  id: 'rigidity',
  label: 'Rigid or fluid tissue',
  scene: {
    tissue: { cells: 200, relax: 5, seed: 1, settle: true },
    mechanics: { p0: 3.4 },
    dynamics: { dt: 0.02, noise: 0.01, stepsPerFrame: 40 },
    view: { cells: 'shape', trails: true, graph: 'msd' },
  },
  guide: {
    intro: 'The same sheet of cells can behave like a solid or like a liquid, without any change in density. One number decides: the target shape index <i>p</i><sub>0</sub> = <i>P</i><sub>0</sub>/√<i>A</i><sub>0</sub>.',
    sections: [
      {
        title: 'What you see',
        body: [
          'Every vertex is shaken by a little noise. Dark lines trace the recent path of each cell centre. Blue cells are compact, red cells are elongated.',
          'The graph shows how far cells have come on average since the measurement started: the mean-square displacement ⟨Δ<i>r</i>²⟩, in units of the cell area.',
        ],
      },
      {
        title: 'Try it',
        body: ['Press <b>Run</b> and let it go on for a few hundred time units. Then switch to another value. The last few runs stay in the graph for comparison.'],
        tries: [
          compare(3.4, 'rigid'),
          compare(3.81, 'at the transition'),
          compare(4, 'fluid'),
        ],
      },
      {
        title: 'What to look for',
        list: [
          'In the rigid tissue the curve bends over. Each cell rattles in the cage made by its neighbours and hardly ever leaves it.',
          'In the fluid tissue the curve keeps rising. Neighbours change places all the time and cells wander off.',
          'With <i>p</i><sub>0</sub> = 3.4 no cell can reach its preferred perimeter: the mean shape index stays close to 3.8, and all junctions are under tension. With <i>p</i><sub>0</sub> = 4.0 the cells do reach it, and the tension is gone.',
        ],
      },
      {
        title: 'Why 3.81?',
        body: [
          'Many shapes have the same area and a long perimeter, but few have the same area and a short one. The shortest perimeter per √area that a disordered sheet of cells can have is about 3.81, close to that of a regular pentagon. If <i>p</i><sub>0</sub> lies above it, cells can change their shape at no cost, so nothing resists a rearrangement. If it lies below, every change of shape costs energy.',
          'A perfect honeycomb gets down to 3.72, the shape index of a regular hexagon.',
        ],
      },
      {
        title: 'Questions',
        list: [
          'Colour the junctions by tension. What happens to it as <i>p</i><sub>0</sub> goes up?',
          'Turn the noise up at <i>p</i><sub>0</sub> = 3.4. Can you melt the tissue?',
          'Set <i>A</i><sub>0</sub> to 1.2 and keep <i>p</i><sub>0</sub>. The box does not change, so the cells cannot grow. Which way does the tissue move, and why? The <b>Tissue</b> tab shows the shape index in terms of the real cell area.',
        ],
      },
    ],
    references: ['bi2015', 'bi2016', 'farhadifar2007'],
  },
};
