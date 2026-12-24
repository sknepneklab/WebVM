// Choosing cells by where they are.

#pragma once

#include <vector>

#include "tissue.hpp"

namespace webvm
{

  //! A crescent that opens upwards, made of two circles as in AJM's make_chick_embryo.
  /*! It holds what lies inside the first circle but outside the second, whose
   *  centre is further up. Lengths are in units of the radius of a disc with
   *  the area of the tissue, and the first circle has its centre in the middle of the tissue.
   */
  struct Crescent
  {
    double outer = 0.75;             //!< Radius of the first circle
    double inner = 0.9;              //!< Radius of the second circle
    double separation = 0.3375;      //!< Distance between the centres
  };

  //! Ids of the cells whose centres lie in the crescent.
  std::vector<int> cells_in(Tissue& tissue, const Crescent& crescent);

}
