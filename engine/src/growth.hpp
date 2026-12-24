// Cells that change their size or leave the tissue.
//
// Not part of AJM. A cell can grow or shrink to a new preferred area at a
// constant rate. It keeps its target shape index.
//
// A cell that leaves shrinks to nothing. Its preferred area goes to zero and,
// because that alone does not overcome the pull of a tense tissue, it also
// has to lose area at least at the given rate. If it is still there when its
// preferred area is zero, it contracts without changing its shape. The
// neighbours take over its place: its short sides flip one by one, and
// Topology removes the last triangle.

#pragma once

#include "tissue.hpp"

namespace webvm
{

  class Growth
  {
    public:

      double rate = 0.1;           //!< Change of size per unit time. A cell of normal size is gone after 1/rate
      double cell_area = 1.0;      //!< Area that corresponds to a size of one

      //! Make leaving cells contract. Call it once the velocities follow from the forces.
      void apply(Tissue& tissue, double dt) const;

      //! Bring the preferred areas and perimeters closer to their goals.
      void step(Tissue& tissue, double dt) const;
  };

}
