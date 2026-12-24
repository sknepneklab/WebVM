#include "force_perimeter.hpp"

namespace webvm
{

  namespace
  {
    //! dE/dP, the tension a cell puts on each of its sides.
    double dE_dP(const TypeParam& k, FH fh)
    {
      const auto& d = fh->data();
      return fh->is_cell() ? 2.0*k[d.type]*(d.perim - d.P0) : 0.0;
    }
  }

  void ForcePerimeter::add_forces(EH eh)
  {
    HE he = eh->he();
    const double tension = dE_dP(_k, he->face()) + dE_dP(_k, he->pair()->face());
    const Vec f = tension*he->data().direction();
    he->from()->data().force += f;
    he->to()->data().force -= f;
    eh->data().tension += tension;
  }

  void ForcePerimeter::add_stress(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
    {
      if (!fh->is_cell() || fh->data().area == 0.0)
        continue;
      const double c = dE_dP(_k, fh)/fh->data().area;
      for (HE he : tissue.around(fh))
      {
        const Vec l = he->data().l, t = he->data().direction();
        fh->data().stress += SymTensor{c*l.x*t.x, c*l.x*t.y, c*l.y*t.y};
      }
    }
  }

  double ForcePerimeter::energy(Tissue&, FH fh)
  {
    if (!fh->is_cell())
      return 0.0;
    const auto& d = fh->data();
    const double dP = d.perim - d.P0;
    return _k[d.type]*dP*dP;
  }

}
