// Myosin on the junctions, and how stress feeds back on it.
//
// Follows AJM's integrator_q_myosin with average_stress and delay_myo, and
// what its topology does with stress_based_myo (Rastko Sknepnek).
//
// Every cell has its own myosin m on its own side of a junction. With the
// feedback on, the myosin follows the stress around the cell:
//
//    dm/dt = (m0 (t . n)^power - m)/tau,
//
// where t is the direction of the side and n the axis along which the stress
// is most tensile. The stress is the mean over the cell itself and the cells
// of the same type up to a number of neighbour shells away. All stresses are
// taken before any myosin changes. With viscous set, the stress includes the
// one from wet friction, as with full_stress in AJM.
//
// After a flip, or any other change of connectivity, a new side starts with
// m0 (t . n)^power, now with the axis n of the cell's own stress.
//
// A type with m0 = 0 has no myosin.
//
// AJM counts neighbour shells also through the outside of the tissue, so that
// two cells at opposite ends of an open tissue can be second neighbours. Here
// shells go through cells only.

#pragma once

#include <cstdint>
#include <vector>

#include "force.hpp"
#include "tissue.hpp"

namespace webvm
{

  class Myosin
  {
    public:

      TypeParam m0{0.0};             //!< Most myosin a side can have, per cell type
      double tau = 20.0;             //!< Time in which it follows the stress
      int shells = 2;                //!< The stress is averaged up to this many neighbours away
      int power = 2;                 //!< How sharply it picks out sides along the axis; even
      bool feedback = true;          //!< If off, the myosin of a side stays as it is
      bool viscous = false;          //!< Does it also feel the stress from wet friction?

      enum class Start
      {
        AlongX,                      //!< m0 (t . x)^power
        Even                         //!< m0/2 on every side
      };

      //! Give all sides their first myosin.
      void start(Tissue& tissue, Start how);

      //! Advance by dt. The cell stresses must be up to date. The version tells whether the connectivity has changed.
      void step(Tissue& tissue, double dt, std::uint32_t version);

      //! Is there a side that still needs a value?
      bool unfilled(Tissue& tissue);

      //! Give new sides a value that follows from the stress of their cell.
      void fill(Tissue& tissue);

      //! Call after cells have changed their type.
      void reset() { _known = false; }

    private:

      double along(double cosine) const;
      SymTensor felt(FH fh) const;
      void find_neighbours(Tissue& tissue);

      // Cells of the same type around cell k (itself included) are _near[_start[k]] to _near[_start[k + 1] - 1].
      std::vector<int> _cell, _start, _near;
      std::uint32_t _version = 0;
      int _shells = -1;
      bool _known = false;
  };

}
