#include "force_repulsion.hpp"

#include <algorithm>

namespace webvm
{

  // The cells whose centres lie in a circle are connected through junctions between them (a property of the Delaunay
  // triangulation), so it is enough to walk from neighbour to neighbour inside the circle.
  const std::vector<ForceRepulsion::Near>& ForceRepulsion::near(Tissue& tissue, FH fh)
  {
    _near.clear();
    _near.push_back({fh, Vec(), 0.0});
    for (std::size_t k = 0; k < _near.size(); k++)
      for (HE he : tissue.around(FH(_near[k].cell)))
      {
        FH other = he->pair()->face();
        const Vec d = tissue.box().min_image(other->data().centre - fh->data().centre);
        const double r = d.len();
        if (r < _range[0] && std::none_of(_near.begin(), _near.end(), [&](const Near& n) { return n.cell == other; }))
          _near.push_back({other, d, r});
      }
    _near.erase(_near.begin());
    return _near;
  }

  bool ForceRepulsion::add_centre_forces(Tissue& tissue)
  {
    if (acts())
      for (FH fh : tissue.faces())
        for (const Near& n : near(tissue, fh))
          if (n.r > 0.0)
            fh->data().force -= (_k[0]*(_range[0] - n.r)/n.r)*n.d;
    return true;
  }

  void ForceRepulsion::add_stress(Tissue& tissue)
  {
    if (!acts())
      return;
    for (FH fh : tissue.faces())
    {
      auto& d = fh->data();
      if (!(d.area > 0.0))
        continue;
      for (const Near& n : near(tissue, fh))
        if (n.r > 0.0)
          d.stress += (-0.5*_k[0]*(_range[0] - n.r)/(n.r*d.area))*SymTensor{n.d.x*n.d.x, n.d.x*n.d.y, n.d.y*n.d.y};
    }
  }

  double ForceRepulsion::energy(Tissue& tissue, FH fh)
  {
    double e = 0.0;
    if (acts())
      for (const Near& n : near(tissue, fh))
        e += 0.25*_k[0]*(_range[0] - n.r)*(_range[0] - n.r);
    return e;
  }

}
