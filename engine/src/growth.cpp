#include "growth.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  void Growth::apply(Tissue& tissue, double dt) const
  {
    for (FH fh : tissue.faces())
    {
      if (!fh->is_cell() || !fh->data().leaving || !(fh->data().area > 0.0))
        continue;
      const double wanted = -std::min(rate*cell_area, 0.25*fh->data().area/dt);

      // A very tense tissue can pull a small cell into a slit and keep it open. A cell that should have gone
      // by now contracts as a whole, without changing its shape, so nothing can hold it up.
      if (!(fh->data().size > 0.0))
      {
        Vec mean, centre, r;
        for (HE he : tissue.around(fh))
        {
          mean += (1.0/fh->nsides)*he->from()->data().vel;
          centre += (1.0/fh->nsides)*r;
          r += he->data().l;
        }
        const double shrink = 0.5*wanted/fh->data().area;
        r = Vec();
        for (HE he : tissue.around(fh))
        {
          if (!he->from()->fixed)
            he->from()->data().vel = mean + shrink*(r - centre);
          r += he->data().l;
        }
        continue;
      }

      // dA/dt is the sum of velocity times gradient of the area over the vertices.
      auto gradient = [](HE he)
      {
        const Vec d = he->prev()->data().l + he->data().l;
        return he->from()->fixed ? Vec() : 0.5*Vec(d.y, -d.x);
      };
      double now = 0.0, norm2 = 0.0;
      for (HE he : tissue.around(fh))
      {
        const Vec g = gradient(he);
        now += dot(he->from()->data().vel, g);
        norm2 += g.len2();
      }
      if (now <= wanted || !(norm2 > 0.0))
        continue;
      const double push = (now - wanted)/norm2;
      for (HE he : tissue.around(fh))
        he->from()->data().vel -= push*gradient(he);
    }
  }

  void Growth::step(Tissue& tissue, double dt) const
  {
    for (FH fh : tissue.faces())
    {
      auto& d = fh->data();
      if (!fh->is_cell() || d.size == d.goal || !(d.size > 0.0))
        continue;
      const double size = d.size < d.goal ? std::min(d.goal, d.size + rate*dt) : std::max(d.goal, d.size - rate*dt);
      const double area = size/d.size, length = std::sqrt(area);
      d.size = size;
      d.A0 *= area;
      d.girth *= length;
      d.shared *= length;
      d.P0 *= length;
    }
  }

}
