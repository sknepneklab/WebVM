#include "region.hpp"

#include <cmath>
#include <stdexcept>

namespace webvm
{

  std::vector<int> cells_in(Tissue& tissue, const Crescent& c)
  {
    if (!(c.outer > 0.0) || !(c.inner > 0.0) || !(c.separation > std::fabs(c.outer - c.inner)) || !(c.separation < c.outer + c.inner))
      throw std::invalid_argument("The two circles of the crescent must cross.");
    double area = 0.0;
    Vec centre;
    for (FH fh : tissue.faces())
      if (fh->is_cell())
      {
        area += fh->data().area;
        centre += fh->data().area*fh->data().rc;
      }
    if (!(area > 0.0))
      return {};
    centre = tissue.box().periodic() ? Vec() : (1.0/area)*centre;
    const double R = std::sqrt(area/M_PI);
    const double tips = 0.5*(c.outer*c.outer - c.inner*c.inner + c.separation*c.separation)/c.separation;      // height at which the circles cross
    std::vector<int> found;
    for (FH fh : tissue.faces())
    {
      if (!fh->is_cell())
        continue;
      const Vec r = (1.0/R)*(fh->data().rc - centre);
      if (r.len() <= c.outer && (r - Vec(0.0, c.separation)).len() >= c.inner && r.y <= tips)
        found.push_back(fh.idx());
    }
    return found;
  }

}
