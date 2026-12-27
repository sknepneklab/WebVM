#include "force_propulsion.hpp"

#include <cmath>

namespace webvm
{

  void ForcePropulsion::add_forces(EH eh)
  {
    // Each side of a cell starts at one of its vertices, so going over all sides reaches every vertex once.
    HE he = eh->he();
    for (HE side : {he, he->pair()})
    {
      FH fh = side->face();
      if (pushes(fh))
        side->from()->data().force += (_f[fh->data().type]/fh->nsides)*fh->data().n;
    }
  }

  bool ForcePropulsion::add_centre_forces(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
      if (pushes(fh))
        fh->data().force += _f[fh->data().type]*fh->data().n;
    return true;
  }

  void ForcePropulsion::advance(Tissue& tissue, double dt, RNG& rng)
  {
    for (FH fh : tissue.faces())
    {
      // Without a push the direction does not matter. No random numbers are used up then, so a passive run stays the same.
      if (!pushes(fh) || !(_Dr[fh->data().type] > 0.0))
        continue;
      const double turn = std::sqrt(2.0*_Dr[fh->data().type]*dt)*rng.gauss_rng();
      const double c = std::cos(turn), s = std::sin(turn);
      const Vec n = fh->data().n;
      fh->data().n = Vec(c*n.x - s*n.y, s*n.x + c*n.y).unit();         // unit() keeps rounding errors from adding up
    }
  }

}
