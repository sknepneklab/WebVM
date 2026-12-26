// Finding the nearest state at rest, that is a minimum of the energy.
//
// The FIRE algorithm (Bitzek et al., Phys. Rev. Lett. 97, 170201 (2006)),
// derived from AJM's integrator_fire (Rastko Sknepnek). The vertices move like
// frictionless masses that are turned towards the force, and they are stopped
// as soon as they go uphill.
//
// Differences from AJM:
//  - The two ends of a short junction under tension are heavier. Such a
//    junction is stiff, and everything else would have to wait for it.
//  - No vertex moves too far at once, and the time step has an upper limit
//    that follows from the stiffness of the cells.
//  - Constraints hold some vertices. What they take away from the force does
//    not count.
//  - Only the force decides whether the tissue is at rest. In AJM the energies
//    of two successive steps have to agree as well.

#pragma once

#include <vector>

#include "constraints.hpp"
#include "tissue.hpp"

namespace webvm
{

  class Relaxer
  {
    public:

      double tolerance = 1e-6;      //!< At rest, the root mean square of the forces is below this times stiffness times cell size
      int most = 4000;              //!< It gives up after so many iterations

      //! Begin again from standstill. The stiffness is that of a cell.
      void start(Tissue& tissue, double stiffness, double cell_size);

      //! Look at the forces and tensions that have just been computed. True if the tissue is at rest, or if it is time to give up.
      bool done(Tissue& tissue, Constraints& constraints);
      bool at_rest() const { return _at_rest; }
      int iterations() const { return _count; }
      double force() const { return _force; }              //!< As it is compared with the tolerance

      //! One iteration, after done(). No vertex moves further than max_move.
      void step(Tissue& tissue, Constraints& constraints, double max_move);

    private:

      std::vector<double> _mass;                           //!< By vertex id
      std::vector<Vec> _vel;
      double _stiffness = 1.0, _force_scale = 1.0, _most_dt = 0.1;
      double _dt = 0.01, _alpha = 0.1, _force = 0.0;
      int _uphill_ago = 0, _count = 0;
      bool _at_rest = false;
  };

}
