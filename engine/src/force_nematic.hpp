// Active stress of a cell along an axis of its own.
//
// Follows AJM's force_lin and force_myo_lin (Rastko Sknepnek). Every cell
// carries the stress
//
//    S = -zeta Q,    Q = sum_h w_h t_h t_h / sum_h w_h - I/2,
//
// where h runs over the sides of the cell and t_h is the unit vector along
// one of them. The weight w_h says what sets the axis:
//
//    length  myosin   w_h
//      1       0      length of the side: the axis is that of the cell shape
//      0       1      myosin on the side
//      1       1      length times myosin
//
// With zeta < 0 the cell contracts along the axis, with zeta > 0 it extends.
//
// The forces follow from the stress exactly as they do for the pressure of a
// cell: a side with the stresses S and S' of the cells on its left and right
// passes (S - S') (e_z x l)/2 on to each of its two ends. This moves the side
// but does not pull its ends together, so it adds nothing to the junction
// tension.
//
// If a cell has no weight at all, for example no myosin, then Q = 0. AJM takes
// -I/2 in that case, which is a pressure. A cell that is being removed has no
// active stress.
//
// Parameters: zeta, length, myosin (per cell type)

#pragma once

#include "force.hpp"

namespace webvm
{

  class ForceNematic : public Force
  {
    public:

      ForceNematic() { declare("zeta", _zeta); declare("length", _length); declare("myosin", _myosin); }
      void prepare(Tissue& tissue) override;           //!< Work out Q of every cell
      void add_forces(EH eh) override;
      void add_stress(Tissue& tissue) override;
      double energy(Tissue&, FH) override { return 0.0; }

    private:

      SymTensor stress(FH fh) const;

      TypeParam _zeta{0.0};
      TypeParam _length{1.0};
      TypeParam _myosin{0.0};
  };

}
