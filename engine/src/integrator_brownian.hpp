// Overdamped dynamics, zeta dr/dt = F + noise.
//
// Derived from AJM's integrator_brownian (Rastko Sknepnek).

#pragma once

#include <string>

#include "constraints.hpp"
#include "rng.hpp"
#include "tissue.hpp"

namespace webvm
{

  class IntegratorBrownian
  {
    public:

      double dt = 0.01;             //!< Time step
      double friction = 1.0;        //!< Friction of a vertex with the substrate, zeta
      double temperature = 0.0;     //!< Strength of the noise, T; the diffusion constant of a free vertex is T/zeta

      //! Move every vertex by one time step, using the forces stored on the vertices.
      /*! If a force is not finite, or a vertex would move further than
       *  max_move, nothing moves and the reason is returned. The tissue is
       *  then still intact, so the run can go on with a smaller time step.
       */
      std::string step(Tissue& tissue, Constraints& constraints, RNG& rng, double max_move);
  };

}
