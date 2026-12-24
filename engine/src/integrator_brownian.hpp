// Overdamped dynamics, zeta dr/dt = F + noise.
//
// Derived from AJM's integrator_brownian (Rastko Sknepnek).

#pragma once

#include <string>

#include "constraints.hpp"
#include "driver.hpp"
#include "growth.hpp"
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
      /*! If a force is not finite, or would move a vertex further than
       *  max_move, nothing moves and the reason is returned. The same happens
       *  if the usual size of a random kick is more than a quarter of max_move. The tissue is
       *  then still intact, so the run can go on with a smaller time step.
       */
      std::string step(Tissue& tissue, JunctionDriver& driver, const Growth& growth, Constraints& constraints, RNG& rng, double max_move);
  };

}
