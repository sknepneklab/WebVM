// Soft repulsion between the centres of cells, for the active vertex model only.
//
// Nothing in the energy of the polygons keeps two centres apart. If cells are
// soft or push hard, two centres can come so close that the junction between
// them turns with the slightest motion, and the forces grow without limit. As in
// Barton et al., PLoS Comput. Biol. 13, e1005569 (2017), centres can therefore
// repel each other,
//
//   U = k/2 (range - r)^2    for r < range.
//
// Parameters: k, range. They are the same for all types of cells.

#pragma once

#include <vector>

#include "force.hpp"

namespace webvm
{

  class ForceRepulsion : public Force
  {
    public:

      ForceRepulsion() { declare("k", _k); declare("range", _range); }
      void add_forces(EH) override { }                       //!< Nothing acts on vertices
      bool add_centre_forces(Tissue& tissue) override;
      void add_stress(Tissue& tissue) override;
      double energy(Tissue& tissue, FH fh) override;         //!< A pair is shared equally by its two cells

    private:

      struct Near
      {
        FH cell;
        Vec d;                                               //!< To its centre
        double r = 0.0;
      };
      //! All cells whose centres are within the range.
      const std::vector<Near>& near(Tissue& tissue, FH fh);
      bool acts() const { return centres && _k[0] > 0.0 && _range[0] > 0.0; }

      TypeParam _k{0.0};
      TypeParam _range{0.0};
      std::vector<Near> _near;
  };

}
