// Pushing one junction through a T1.
//
// Not part of AJM. The length of the chosen junction is imposed: it shrinks at
// a constant speed, flips, and grows at the same speed. It is let go once it
// would no longer grow by itself, or is as long as it was at the start.
// Everything else, including where the junction lies and how it turns, follows
// the equations of motion. If the speed is low, the energy along the way is
// the energy barrier of the T1.

#pragma once

#include <cstdint>
#include <string>

#include "tissue.hpp"
#include "topology.hpp"

namespace webvm
{

  class JunctionDriver
  {
    public:

      enum class Phase { Idle, Shrinking, Growing, Done, Failed };

      //! Take hold of a junction. The speed is a length per unit time.
      bool start(Tissue& tissue, int edge, double speed, std::string& reason);
      void release() { _phase = Phase::Idle; }

      bool active() const { return _phase == Phase::Shrinking || _phase == Phase::Growing; }
      Phase phase() const { return _phase; }
      int edge() const { return _edge; }

      //! Length of the junction, counted as negative before the flip.
      double progress(Tissue& tissue) const;

      //! Ids of the two cells that touch at the start (0, 1), and of the two that will touch after the flip (2, 3).
      int cell(int i) const { return _cell[i]; }

      //! Impose the velocity of the junction. Call it once the velocities follow from the forces.
      void apply(Tissue& tissue);

      //! Flip the junction when it is short enough and let go of it at the end. Call it after the vertices have moved.
      bool step(Tissue& tissue, Topology& topology, double dt);

    private:

      Phase _phase = Phase::Idle;
      int _edge = -1;
      std::uint32_t _uid = 0;
      int _cell[4] = {-1, -1, -1, -1};
      double _speed = 0.0;
      double _full = 0.0;       //!< Length at which to let go
      double _last = 0.0;       //!< Progress when it was let go
      double _growing_for = 0.0;
      double _free = 0.0;       //!< How fast it would grow if it were not held
      bool _wanted_to_grow = false;
  };

}
