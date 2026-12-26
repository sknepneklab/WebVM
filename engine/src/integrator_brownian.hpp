// Overdamped dynamics, zeta dr/dt = F + noise.
//
// With wet friction the left-hand side is that of wet_friction.hpp instead, and
// there can be no noise: random forces would have to be correlated between vertices.
//
// Derived from AJM's integrator_brownian (Rastko Sknepnek).

#pragma once

#include <string>

#include "constraints.hpp"
#include "driver.hpp"
#include "growth.hpp"
#include "rng.hpp"
#include "tissue.hpp"
#include "wet_friction.hpp"

namespace webvm
{

  class IntegratorBrownian
  {
    public:

      double dt = 0.01;             //!< Time step. While the tissue is sheared to and fro, the steps can be shorter
      double friction = 1.0;        //!< Friction of a vertex with the substrate, zeta. It can be zero if there is wet friction
      double temperature = 0.0;     //!< Strength of the noise, T; the diffusion constant of a free vertex is T/zeta

      //! Move every vertex by one time step, using the forces stored on the vertices.
      /*! If a force is not finite, or would move a vertex further than
       *  max_move, nothing moves and the reason is returned. The same happens
       *  if the usual size of a random kick is more than a quarter of max_move. The tissue is
       *  then still intact, so the run can go on with a smaller time step.
       *  The version is that of the connectivity. If the box is being sheared,
       *  the velocities are those relative to the shear.
       */
      std::string step(Tissue& tissue, WetFriction& wet, std::uint32_t version, JunctionDriver& driver, const Growth& growth,
                       Constraints& constraints, RNG& rng, double max_move, double dt, double shear_rate = 0.0);
  };

}
