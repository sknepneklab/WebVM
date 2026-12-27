#include "flow.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  namespace
  {
    constexpr int every = 10;        // steps between measurements
  }

  void Flow::remember(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
    {
      if (fh.idx() >= static_cast<int>(_before.size()))
        _before.resize(fh.idx() + 1);
      _before[fh.idx()] = fh->data().rc;
    }
    _strain_before = tissue.box().strain();
    _since = 0.0;
    _count = 0;
  }

  void Flow::start(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
      fh->data().flow = Vec();
    _weight = _shear = 0.0;
    remember(tissue);
  }

  void Flow::skip(Tissue& tissue) { remember(tissue); }

  void Flow::step(Tissue& tissue, double dt)
  {
    _since += dt;
    if (++_count < every)
      return;
    const double keep = memory > 0.0 ? std::exp(-_since/memory) : 0.0;
    for (FH fh : tissue.faces())
      if (fh->is_cell())
      {
        const Vec v = (1.0/_since)*displacement(tissue.box(), _before[fh.idx()], _strain_before, fh->data().rc);
        fh->data().flow = keep*fh->data().flow + (1.0 - keep)*v;
      }
    _shear = keep*_shear + (1.0 - keep)*(tissue.box().strain() - _strain_before)/_since;
    _weight = keep*_weight + (1.0 - keep);
    remember(tissue);
  }

  std::vector<Bins<FlowField::Cell>::Point> FlowField::cells(Tissue& tissue, const Flow& flow)
  {
    std::vector<Bins<Cell>::Point> all;
    for (FH fh : tissue.faces())
      if (fh->is_cell())
        all.push_back({fh->data().rc, {flow.velocity(fh), std::max(0.0, fh->data().area)}});
    return all;
  }

  FlowField::FlowField(Tissue& tissue, const Flow& flow, double width) : _width{width}, _bins(tissue.box(), cells(tissue, flow), 3.5*width) { }

  FlowField::Sample FlowField::at(const Vec& r) const
  {
    double weight = 0.0, covered = 0.0;
    Vec slope, sum, dx, dy;                              // sums of w, grad w, w v, dw/dx v and dw/dy v
    const double c = 0.5/(_width*_width);
    _bins.near(r, [&](const Cell& cell, const Vec& d)
    {
      const double w = std::exp(-c*d.len2());
      const Vec g = (2.0*c*w)*d;                         // gradient with respect to r
      weight += w;
      covered += w*cell.area;
      slope += g;
      sum += w*cell.v;
      dx += g.x*cell.v;
      dy += g.y*cell.v;
    });
    Sample s;
    // Inside the tissue the weights times the cell areas add up to the integral of the Gaussian, at a straight edge to half of it.
    s.inside = covered > 0.45*2.0*M_PI*_width*_width;
    if (weight > 0.0)
    {
      s.v = (1.0/weight)*sum;
      const Vec vx = (1.0/weight)*(dx - slope.x*s.v), vy = (1.0/weight)*(dy - slope.y*s.v);        // dv/dx and dv/dy
      s.divergence = vx.x + vy.y;
      s.rotation = vx.y - vy.x;
    }
    return s;
  }

}
