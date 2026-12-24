// Line tension on free junctions, E = tension x length.
//
// It stands for the actomyosin cable ("purse string") that forms around a
// wound. The outline of an open tissue has its own value. Both are zero
// unless set, and then the margin feels only the cells behind it.
//
// Derived from AJM's force_boundary_tension (Rastko Sknepnek), which acted on
// every edge whose two ends carried a boundary flag, including interior ones.
// Here an edge counts only if a wound or the outside is on one of its sides.
//
// Parameters: wound, outline (positive contracts; per type of the cell behind)

#pragma once

#include "force.hpp"

namespace webvm
{

  class ForceMargin : public Force
  {
    public:

      ForceMargin() { declare("wound", _wound); declare("outline", _outline); }
      void add_forces(EH eh) override;
      void add_stress(Tissue& tissue) override;
      double energy(Tissue& tissue, FH fh) override;

    private:

      double line_tension(HE he) const;

      TypeParam _wound{0.0};
      TypeParam _outline{0.0};
  };

}
