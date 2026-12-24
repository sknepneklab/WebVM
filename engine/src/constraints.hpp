// Two things that must not happen between flips.
//
// Not part of AJM. The energy of the model does not notice if the boundary of
// a cell, of a wound or of the whole tissue runs through itself, and junctions
// that may not flip can shrink to nothing. Two rules prevent this:
//
//  - a junction does not become shorter than about min_length. Junctions this
//    short normally flip, so this concerns only those that may not, for
//    example because they touch the outline;
//  - a vertex does not come closer than about min_length to another side of
//    the same cell, wound or outline. It can slide along that side and move
//    away again; the two do not stick.
//
// In a tissue that is not very soft the second rule hardly ever acts on cells.
//
// Both take away the part of the velocity that would break the rule in the
// coming step. The total momentum does not change. The limit is a little below
// min_length, so that a junction which may flip still gets short enough to.

#pragma once

#include <cstdint>
#include <vector>

#include "tissue.hpp"

namespace webvm
{

  class Constraints
  {
    public:

      bool enabled = true;
      double min_length = 0.0;

      //! Correct the velocities stored on the vertices, before a step of length dt.
      void apply(Tissue& tissue, double dt);

      //! Tell how far the fastest vertex has just moved.
      void moved(double distance) { _drift += distance; }

      //! Call after a change of connectivity.
      void reset() { _stale = true; }

    private:

      //! A vertex and a side of the same face that are not far apart.
      struct Pair
      {
        VH p;
        HE side;
      };

      void find_pairs(Tissue& tissue, double cutoff);

      std::vector<Pair> _pairs;
      double _drift = 0.0;
      bool _stale = true;
  };

}
