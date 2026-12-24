// Perimeter elasticity, E = k (P - P0)^2 per cell.
//
// Derived from AJM's force_perimeter (Rastko Sknepnek), where the energy is
// (gamma/2) P^2 - lambda P. The two agree, up to a constant, for gamma = 2k
// and lambda = gamma P0.
//
// Parameters: k

#pragma once

#include "force.hpp"

namespace webvm
{

  class ForcePerimeter : public Force
  {
    public:

      ForcePerimeter() { declare("k", _k); }
      void add_forces(EH eh) override;
      void add_stress(Tissue& tissue) override;
      double energy(Tissue& tissue, FH fh) override;

    private:

      TypeParam _k{1.0};
  };

}
