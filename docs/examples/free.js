export default {
  id: 'free',
  label: 'Free exploration',
  scene: { view: { graph: 'none' } },
  guide: {
    intro: 'A sheet of cells to play with. Choose a tissue, change its mechanics and watch it respond.',
    sections: [
      {
        title: 'Where to start',
        list: [
          'Press <b>Run</b>. The cells relax towards their preferred area and perimeter.',
          'Move the slider for <i>p</i><sub>0</sub> on the <b>Tissue</b> tab. Below about 3.81 the junctions pull tight and the tissue is stiff. Above it the cells become floppy.',
          'Make <i>A</i><sub>0</sub> larger than the mean area. In a periodic box the cells cannot grow, so the pressure rises. An open tissue spreads instead.',
          'Let the cells push themselves: raise the speed <i>v</i><sub>0</sub> on the <b>Tissue</b> tab. Arrows show where each cell wants to go.',
          'On the <b>Display</b> tab, colour cells by pressure and junctions by tension.',
        ],
      },
    ],
  },
};
