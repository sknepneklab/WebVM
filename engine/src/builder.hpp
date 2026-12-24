// Making tissues.
//
// Every tissue starts as the Voronoi tessellation of a periodic set of seeds.
// A periodic tissue is all of it. An open tissue is a patch cut out of a
// larger one.

#pragma once

#include "rng.hpp"
#include "tissue.hpp"

namespace webvm
{

  enum class Lattice
  {
    Hexagonal,     //!< Regular hexagons
    Random         //!< Random seeds, evened out by Lloyd's algorithm
  };

  enum class Shape
  {
    Disc,
    Rectangle
  };

  struct TissueSpec
  {
    int cells = 400;                         //!< Number of cells
    double cell_area = 1.0;                  //!< Mean cell area
    double aspect = 1.0;                     //!< Width over height (periodic box or open rectangle)
    Lattice lattice = Lattice::Random;
    Shape shape = Shape::Disc;               //!< Open tissues only
    int relax = 5;                           //!< Lloyd iterations for random seeds; fewer gives more disorder
  };

  //! Fill a periodic box. A hexagonal tissue gets the nearest number of cells that fits; its box adapts to the lattice.
  void build_periodic(Tissue& tissue, const TissueSpec& spec, RNG& rng);

  //! Make a patch with a free edge, with exactly the requested number of cells.
  void build_open(Tissue& tissue, const TissueSpec& spec, RNG& rng);

}
