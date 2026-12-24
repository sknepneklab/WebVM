// Area elasticity, E = k (A - A0)^2 per cell.
//
// Derived from AJM's force_area (Rastko Sknepnek), where the energy is
// (kappa/2)(A - A0)^2. The two agree for kappa = 2k.
//
// Parameters: k

#pragma once

#include "force.hpp"

namespace webvm
{

  class ForceArea : public Force
  {
    public:

      ForceArea() { declare("k", _k); }
      void add_forces(EH eh) override;
      void add_stress(Tissue& tissue) override;
      double energy(Tissue& tissue, FH fh) override;

    private:

      TypeParam _k{1.0};
  };

}
