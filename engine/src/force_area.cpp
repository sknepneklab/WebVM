#include "force_area.hpp"

namespace webvm
{

  namespace
  {
    //! dE/dA. Wounds and the outside push with nothing.
    double dE_dA(const TypeParam& k, FH fh)
    {
      const auto& d = fh->data();
      return fh->is_cell() ? 2.0*k[d.type]*(d.area - d.A0) : 0.0;
    }
  }

  void ForceArea::add_forces(EH eh)
  {
    HE he = eh->he();
    // The same force acts on both ends: it moves the junction sideways.
    const Vec f = 0.5*(dE_dA(_k, he->face()) - dE_dA(_k, he->pair()->face()))*he->data().l.ez_cross_v();
    he->from()->data().force += f;
    he->to()->data().force += f;
  }

  void ForceArea::add_stress(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
    {
      const double p = dE_dA(_k, fh);
      fh->data().stress += SymTensor{p, 0.0, p};
    }
  }

  double ForceArea::energy(Tissue&, FH fh)
  {
    if (!fh->is_cell())
      return 0.0;
    const auto& d = fh->data();
    const double dA = d.area - d.A0;
    return _k[d.type]*dA*dA;
  }

}
