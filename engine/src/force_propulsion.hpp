// Self-propulsion. Every cell pushes itself along a direction n of its own.
//
// The total force on a cell is f n, shared equally by its vertices. The
// direction turns at random: its angle diffuses with constant Dr, so that the
// correlation of n with its earlier value decays as exp(-Dr t).
//
// This is not the rule of AJM's force_self_propulsion (Rastko Sknepnek),
// where a vertex feels the average of the pushes of the cells around it. The
// two agree if all cells have six vertices and f is twice AJM's v0.
//
// In the active vertex model the cell pushes its centre instead of its vertices.
//
// The force does not derive from an energy. It pushes against the substrate
// and does not enter the junction tensions or the cell stresses. A cell that
// is being removed does not push.
//
// Parameters: f, Dr (per cell type)

#pragma once

#include "force.hpp"

namespace webvm
{

  class ForcePropulsion : public Force
  {
    public:

      ForcePropulsion() { declare("f", _f); declare("Dr", _Dr); }
      void add_forces(EH eh) override;
      bool add_centre_forces(Tissue& tissue) override;                 //!< The whole push acts on the centre
      void add_stress(Tissue&) override { }
      double energy(Tissue&, FH) override { return 0.0; }
      void advance(Tissue& tissue, double dt, RNG& rng) override;      //!< Turn the directions

    private:

      bool pushes(FH fh) const { return fh->is_cell() && !fh->data().leaving && _f[fh->data().type] != 0.0; }

      TypeParam _f{0.0};
      TypeParam _Dr{0.0};
  };

}
