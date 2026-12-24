#include "force_margin.hpp"

namespace webvm
{

  //! Line tension of a side of a cell; zero if another cell is across it.
  double ForceMargin::line_tension(HE he) const
  {
    if (!he->face()->is_cell())
      return 0.0;
    const int type = he->face()->data().type;
    switch (he->pair()->face()->kind)
    {
      case FaceKind::Wound:   return _wound[type];
      case FaceKind::Outside: return _outline[type];
      default:                return 0.0;
    }
  }

  void ForceMargin::add_forces(EH eh)
  {
    HE he = eh->he();
    if (he->face()->is_cell() && he->pair()->face()->is_cell())
      return;
    const double tension = line_tension(he) + line_tension(he->pair());
    const Vec f = tension*he->data().direction();
    he->from()->data().force += f;
    he->to()->data().force -= f;
    eh->data().tension += tension;
  }

  void ForceMargin::add_stress(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
    {
      if (!fh->is_cell() || fh->data().area == 0.0)
        continue;
      for (HE he : tissue.around(fh))
      {
        if (he->pair()->face()->is_cell())
          continue;
        const double c = line_tension(he)/fh->data().area;
        const Vec l = he->data().l, t = he->data().direction();
        fh->data().stress += SymTensor{c*l.x*t.x, c*l.x*t.y, c*l.y*t.y};
      }
    }
  }

  double ForceMargin::energy(Tissue& tissue, FH fh)
  {
    double e = 0.0;
    if (fh->is_cell())
      for (HE he : tissue.around(fh))
        if (!he->pair()->face()->is_cell())
          e += line_tension(he)*he->data().len;
    return e;
  }

}
