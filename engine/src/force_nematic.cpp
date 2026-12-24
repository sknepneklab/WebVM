#include "force_nematic.hpp"

#include <algorithm>

namespace webvm
{

  void ForceNematic::prepare(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
    {
      auto& d = fh->data();
      d.Q = SymTensor();
      if (!fh->is_cell())
        continue;
      const bool by_length = _length[d.type] != 0.0, by_myosin = _myosin[d.type] != 0.0;
      double total = 0.0;
      SymTensor sum;
      for (HE he : tissue.around(fh))
      {
        const auto& side = he->data();
        const double w = (by_length ? side.len : 1.0)*(by_myosin ? std::max(0.0, side.myo) : 1.0);
        sum += w*outer(side.direction());
        total += w;
      }
      if (total > 1e-8)
        d.Q = SymTensor{sum.xx/total - 0.5, sum.xy/total, sum.yy/total - 0.5};
    }
  }

  SymTensor ForceNematic::stress(FH fh) const
  {
    const auto& d = fh->data();
    return fh->is_cell() && !d.leaving ? -_zeta[d.type]*d.Q : SymTensor();
  }

  void ForceNematic::add_forces(EH eh)
  {
    HE he = eh->he();
    SymTensor s = stress(he->face());
    s += -1.0*stress(he->pair()->face());
    const Vec f = 0.5*(s*he->data().l.ez_cross_v());
    he->from()->data().force += f;
    he->to()->data().force += f;
  }

  void ForceNematic::add_stress(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
      fh->data().stress += stress(fh);
  }

}
