const v0 = '<i>v</i><sub>0</sub>', p0 = '<i>p</i><sub>0</sub>';
const moves = (what, label) => ({ label, set: { 'model.moves': what } });
const compare = (what, p, v, label) => ({
  label,
  set: { 'mechanics.p0': p, 'activity.v0': v, 'model.moves': what, 'view.graph': 'msd' },
  run: (app) => app.measureAgain({ settle: true }),
});

export default {
  id: 'centres',
  label: 'Vertices or cell centres',
  scene: {
    tissue: { cells: 200, relax: 5, seed: 1, settle: true },
    model: { moves: 'centres' },
    mechanics: { p0: 4 },
    activity: { v0: 0.1, Dr: 0.5 },
    dynamics: { dt: 0.02, stepsPerFrame: 40 },
    view: { cells: 'sides', centres: true, links: true, arrows: 'none', graph: 'msd' },
  },
  guide: {
    intro: 'Two well-known models describe a tissue as a sheet of polygons with the same energy. In one, the corners of the polygons move. In the other, the centres of the cells move, and the corners follow. How much does this choice matter?',
    sections: [
      {
        title: 'What moves',
        body: [
          'In the <b>vertex model</b> each vertex moves on its own. In the <b>active vertex model</b>, also called the self-propelled Voronoi model, each cell has a centre, and the cell is everything that lies closer to this centre than to any other.',
          'Dots mark the centres and thin lines join those of neighbours. Three lines form a triangle, and each triangle belongs to one vertex: the centre of the circle through its three corners.',
        ],
        tries: [moves('centres', 'Move the centres'), moves('vertices', 'Move the vertices')],
        list: [
          'When the centres take over, some junctions jump. The cells turn into the polygons that belong to their centres.',
          'A cell has one centre, which is two numbers. It also has two vertices, since there are twice as many vertices as cells. That makes four numbers. So the vertices have more freedom.',
        ],
      },
      {
        title: 'At rest',
        body: [
          `The first test has no push. Many tissues come to rest, for target shape indices ${p0} from 3.6 to 4.2. How much energy is left? Each dot is one tissue, and the lines go through the medians. This takes about a minute.`,
        ],
        tries: [{ label: 'Compare the two models', set: { 'view.graph': 'rest' }, run: (app) => app.rest.measure() }],
        list: [
          `Below ${p0} = 3.8 the models nearly agree. A little more energy is left if the centres move, because they cannot make every polygon that the vertices can make.`,
          `From ${p0} = 4 on they part. With moving vertices the energy of every tissue drops to zero: all cells have the area and the perimeter they want. With moving centres a little energy is always left. It is hundreds of times smaller than at ${p0} = 3.6, but it is not zero.`,
          `Between about 3.85 and 4 it depends on the tissue. Some with moving vertices reach zero, others do not. Almost all the energy they keep is in cells with four sides, because no such cell can have a shape index below 4, that of a square.`,
        ],
      },
      {
        title: 'Counting wishes',
        body: [
          'Each cell has two wishes: an area and a perimeter. Vertices give four numbers per cell to fulfil them, so there is freedom to spare, and the tissue can change its shape at no cost. It is floppy.',
          'Centres give only two numbers per cell. There are exactly as many wishes as numbers, and nothing is to spare. Sussman and Merkel showed that for this reason a tissue with moving centres never becomes floppy at rest. The transition from rigid to fluid at 3.81 belongs to the vertex model.',
        ],
      },
      {
        title: 'In motion',
        body: ['Now the cells push themselves, as in the example <b>Crawling cells</b>. The graph shows how far they get. Let each run go on for about 300 time units. First a soft tissue with a weak push:'],
        tries: [compare('centres', 4, 0.1, 'Soft, centres move'), compare('vertices', 4, 0.1, 'Soft, vertices move')],
        list: [
          'With moving centres the mean-square displacement is about three times as large, and there are about six times as many T1s.',
          `One reason is how the push acts. Three cells push each vertex, and since they push in different directions, their pushes partly cancel. A centre feels the whole push of its own cell. Cells reach about half of ${v0} here, and only a third if the vertices move.`,
        ],
      },
      {
        body: ['Then a stiff tissue with a strong push:'],
        title: 'In motion, but stiff',
        tries: [compare('centres', 3.6, 0.4, 'Stiff, centres move'), compare('vertices', 3.6, 0.4, 'Stiff, vertices move')],
        list: ['Now the curves are much closer. In a stiff tissue a cell has to wait until its neighbours let it pass, whatever it is that moves.'],
      },
      {
        title: 'Which one to choose?',
        list: [
          'Centres need fewer numbers. Cells never fold or overlap, and T1s happen by themselves, without a rule for how short a junction may get.',
          'Vertices can make any polygon. They are the better choice when single junctions matter: if they carry their own tension, are pulled or are cut. That is why wounds, shear and friction between cells are only there for moving vertices on this page.',
        ],
      },
      {
        title: 'Questions',
        list: [
          'Set the area stiffness <i>k</i><sub>A</sub> to 0 on the <b>Tissue</b> tab and compare the two models at rest again. Each cell now has only one wish. What does the counting predict?',
          `Raise the speed ${v0} to 0.5 in the soft tissue with moving centres. Some centres come very close to each other, and the clock at the bottom of the page slows down. Why does it help to let centres repel each other?`,
          'The colours show the number of neighbours. Do the two models have the same share of cells with six? The <b>Analysis</b> tab has the distribution.',
        ],
      },
    ],
    references: ['barton2017', 'bi2016', 'sussman2018', 'bi2015'],
  },
};
