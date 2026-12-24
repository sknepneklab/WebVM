/** Start from the intact tissue with these settings, cut a hole in the middle and run. */
const cutWith = (label, mechanics) => ({
  label,
  run: async (app) => {
    Object.assign(app.scene.mechanics, mechanics);
    if (!(await app.build())) return;
    if (await app.edit('cut', { cells: app.cellsNearCentre(7) })) await app.run();
  },
});

export default {
  id: 'wound',
  label: 'Cutting and healing',
  scene: {
    tissue: { cells: 200, relax: 5, seed: 2, settle: true },
    mechanics: { p0: 3.4, woundTension: 0 },
    dynamics: { dt: 0.02, noise: 0, stepsPerFrame: 4 },
    view: { cells: 'area', graph: 'wound' },
  },
  guide: {
    intro: 'Forces inside a tissue cannot be seen. One way to find out about them is to cut the tissue with a laser and to watch how it moves.',
    sections: [
      {
        title: 'Try it',
        body: ['Each button makes a tissue, lets it come to rest, destroys seven cells in the middle and lets go. The graph shows how large the wound is.'],
        tries: [
          cutWith('Tense tissue', { A0: 1, p0: 3.4, woundTension: 0 }),
          cutWith('Tense tissue with a purse string', { A0: 1, p0: 3.4, woundTension: 1.5 }),
          cutWith('Softer tissue with a purse string', { A0: 1, p0: 3.75, woundTension: 1.5 }),
          cutWith('Crowded tissue', { A0: 1.2, p0: 3.7, woundTension: 0 }),
        ],
      },
      {
        title: 'What to look for',
        list: [
          '<b>Tense.</b> The wound gapes. The junctions around it were pulling on the cells that are gone, and now nothing pulls back. The first moments tell how strong the tension was.',
          '<b>Purse string.</b> Many tissues build a contractile cable of actin and myosin around a wound. Here it is a line tension along the edge of the wound. In the tense tissue it only makes the wound smaller.',
          '<b>Softer tissue.</b> The same purse string now closes the wound. To close it, the cells at the edge have to leave it one by one and change neighbours, and this is easier where the junctions pull less. Experiments on fly wings found the same: wounds close faster if the tension in the tissue is lowered.',
          '<b>Crowded.</b> The cells would like to be larger than the box allows. They push into the gap and close it without any help.',
        ],
      },
      {
        title: 'Make your own cuts',
        body: [
          'Choose the scissors in the toolbar, or press <b>C</b>. Click a junction, or draw a line across a row of cells.',
          'Compare this with the tool <b>Remove</b>. Dying cells often leave a tissue that way: they shrink, and their neighbours close the gap before a wound can form.',
        ],
      },
      {
        title: 'Questions',
        list: [
          'How strong must the purse string be to close the wound, and how does this depend on <i>p</i><sub>0</sub>? Change both on the <b>Tissue</b> tab.',
          'Does a long cut close as fast as a round one?',
          'Watch the last stage. How do neighbours along the edge of the wound lose contact with it, one after another?',
        ],
      },
    ],
    references: ['tetley2019', 'farhadifar2007', 'alt2017'],
  },
};
