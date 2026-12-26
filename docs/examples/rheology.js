const measure = (app) => app.shear.sweep();

export default {
  id: 'rheology',
  label: 'Small shear, to and fro',
  scene: {
    tissue: { cells: 240, lattice: 'hexagonal', aspect: 1, settle: true },
    mechanics: { p0: 3.5, kA: 1, kP: 0.3 },
    shear: { mode: 'oscillating', amplitude: 0.02, period: 10 },
    dynamics: { dt: 0.02, stepsPerFrame: 10 },
    view: { cells: 'shape', graph: 'stress' },
  },
  guide: {
    intro: 'Shear a tissue gently to and fro, and it answers partly like a spring and partly like a viscous liquid. How much of each depends on how fast you do it.',
    sections: [
      {
        title: 'What you see',
        body: [
          'The box is sheared by <i>γ</i> = <i>γ</i><sub>0</sub> sin <i>ωt</i>, with an amplitude of 2%. The copies of the tissue above and below slide to and fro.',
          'The graph shows the shear stress against the strain. A spring would give a straight line and a liquid an upright ellipse. The tissue gives a tilted ellipse.',
        ],
      },
      {
        title: 'Two numbers',
        body: [
          'Once the start is forgotten, the stress is',
          '<span class="equation"><i>σ</i> = <i>γ</i><sub>0</sub> [ <i>G</i>′ sin <i>ωt</i> + <i>G</i>″ cos <i>ωt</i> ]</span>',
          'The <b>storage modulus</b> <i>G</i>′ is the part of a spring, and it sets the tilt of the ellipse. The <b>loss modulus</b> <i>G</i>″ is the part of a liquid, and it sets how open the ellipse is. The <b>Analysis</b> tab shows both.',
        ],
      },
      {
        title: 'Try it',
        body: ['This goes through 13 frequencies, the fast ones first. It takes less than a minute.'],
        tries: [
          { label: 'Measure over many frequencies', set: { 'view.graph': 'moduli', 'mechanics.p0': 3.5, 'wet.enabled': false }, run: measure },
          { label: 'The same with p₀ = 3.65', set: { 'view.graph': 'moduli', 'mechanics.p0': 3.65, 'wet.enabled': false }, run: measure },
          {
            label: 'The same with friction between cells',
            set: { 'view.graph': 'moduli', 'mechanics.p0': 3.5, 'wet.enabled': true, 'wet.contact': 0.05, 'wet.shape': 0, 'wet.side': 0, 'wet.surface': 1 }, run: measure,
          },
        ],
      },
      {
        title: 'What to look for',
        list: [
          'At low frequency the vertices have time to find their best places. The tissue is soft and hardly loses any energy.',
          'At high frequency they have no time to move, and all cells are deformed alike. <i>G</i>′ is then larger by a factor of exactly 3/2.',
          'In between, <i>G</i>″ has a peak. It lies at the frequency at which the vertices just manage to follow.',
          'The lines are the theory for a honeycomb, which has only one relaxation time: a spring, next to a spring and a dashpot in series. This is the <b>standard linear solid</b>.',
          'As <i>p</i><sub>0</sub> gets closer to 3.72, the tissue becomes softer and slower. Beyond this value the honeycomb is no longer stable.',
          'Friction between cells adds a viscosity. <i>G</i>″ then grows with the frequency instead of going down.',
        ],
      },
      {
        title: 'Questions',
        list: [
          'Set the amplitude to 0.3. Is the loop still an ellipse? What do <i>G</i>′ and <i>G</i>″ mean then?',
          'Choose the arrangement <b>Disordered</b> on the <b>Tissue</b> tab and measure again. Is there still only one relaxation time?',
          'Double <i>k</i><sub>P</sub>. Which way do the two curves move, and why?',
        ],
      },
    ],
    references: ['tong2022', 'tong2023'],
  },
};
