const compare = (v0, Dr, name) => ({
  label: name,
  set: { 'mechanics.p0': 3.6, 'activity.v0': v0, 'activity.Dr': Dr },
  run: (app) => app.measureAgain({ settle: true }),
});
const arrows = (what, label) => ({ label, set: { 'view.arrows': what, 'view.cells': what === 'velocity' ? 'speed' : 'direction' } });

export default {
  id: 'crawling',
  label: 'Crawling cells',
  scene: {
    tissue: { cells: 200, relax: 5, seed: 1, settle: true },
    mechanics: { p0: 3.6 },
    activity: { v0: 0.2, Dr: 0.5 },
    dynamics: { dt: 0.02, stepsPerFrame: 40 },
    view: { cells: 'direction', arrows: 'direction', graph: 'msd' },
  },
  guide: {
    intro: 'Cells are not passive. They hold on to the surface below them and crawl. Here every cell pushes itself in a direction of its own, and the question is whether it gets anywhere.',
    sections: [
      {
        title: 'What you see',
        body: [
          'The arrow in a cell shows which way it pushes, and so does the colour. All cells push equally hard. The directions are random at the start, and each one turns slowly and at random.',
          'The target shape index is <i>p</i><sub>0</sub> = 3.6. Without the push this tissue is rigid: see the example <b>Rigid or fluid tissue</b>.',
        ],
      },
      {
        title: 'How hard do they push?',
        body: ['Two numbers describe the push. The speed <i>v</i><sub>0</sub> says how strong it is. The turning rate <i>D</i><sub>r</sub> says how soon a cell forgets where it was heading: after a time of about 1/<i>D</i><sub>r</sub>. Compare a weak and a strong push over a few hundred time units.'],
        tries: [
          compare(0.2, 0.5, 'v₀ = 0.2, weak'),
          compare(0.6, 0.5, 'v₀ = 0.6, strong'),
        ],
        list: [
          'With the weak push the curve in the graph bends over and stays low. A cell leans on its neighbours, but they do not let it pass.',
          'With the strong push the curve keeps rising. Cells squeeze past each other, and the number of T1s in the bar below the picture goes up all the time. The push has melted the tissue, although <i>p</i><sub>0</sub> is the same.',
        ],
      },
      {
        title: 'Does memory matter?',
        body: ['Now keep the strong push and change how long a cell remembers its direction.'],
        tries: [
          compare(0.6, 2, 'Dᵣ = 2, forgetful'),
          compare(0.6, 0.1, 'Dᵣ = 0.1, stubborn'),
        ],
        list: [
          'Forgetful cells push just as hard, but they turn away before a neighbour has given way. They stay in their cages.',
          'Stubborn cells keep at it for longer, and the tissue flows much faster than before.',
        ],
      },
      {
        title: 'A push is not a motion',
        body: ['Look at how the cells really move. The arrows are now velocities, and a cell that moves with the speed <i>v</i><sub>0</sub> has an arrow as long as the cell.'],
        tries: [arrows('velocity', 'Show velocities'), arrows('direction', 'Show pushes')],
        list: [
          'Most cells are much slower than <i>v</i><sub>0</sub>. Their neighbours push in other directions, and every vertex belongs to three cells.',
          'Neighbours tend to move together, although each one pushes where it likes. They are tied to each other by their shared junctions.',
        ],
      },
      {
        title: 'Can you tell from a still picture?',
        body: ['Watch the mean shape index at the bottom of the page. While the cells are caged it stays at about 3.8. When they flow it is clearly larger. In simulations of a closely related model the tissue starts to flow where the mean shape index passes 3.81, whatever the speed and the turning rate. So the shapes of cells under a microscope can tell whether a tissue is solid or fluid.'],
      },
      {
        title: 'Questions',
        list: [
          'Set <i>p</i><sub>0</sub> to 3.4, and then to 3.8. How hard do the cells have to push now before the tissue flows?',
          'Set the turning rate to 0 on the <b>Tissue</b> tab, so that the cells never turn. After a while no cell passes another any more, although all of them push as hard as before. Why? And why does the tissue as a whole still drift?',
          'Make the tissue open and use a strong push. What happens to its outline?',
        ],
      },
    ],
    references: ['bi2016', 'barton2017', 'bi2015'],
  },
};
