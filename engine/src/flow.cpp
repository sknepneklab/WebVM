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
    _since = 0.0;
    _count = 0;
  }

  void Flow::start(Tissue& tissue)
  {
    for (FH fh : tissue.faces())
      fh->data().flow = Vec();
    _weight = 0.0;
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
        const Vec v = (1.0/_since)*tissue.box().min_image(fh->data().rc - _before[fh.idx()]);
        fh->data().flow = keep*fh->data().flow + (1.0 - keep)*v;
      }
    _weight = keep*_weight + (1.0 - keep);
    remember(tissue);
  }

  FlowField::FlowField(Tissue& tissue, const Flow& flow, double width) : _box{tissue.box()}, _width{width}, _reach{3.5*width}
  {
    std::vector<Entry> all;
    Vec low(1e300, 1e300), high(-1e300, -1e300);
    for (FH fh : tissue.faces())
      if (fh->is_cell())
      {
        const auto& d = fh->data();
        all.push_back({d.rc, flow.velocity(fh), std::max(0.0, d.area)});
        low = Vec(std::min(low.x, d.rc.x), std::min(low.y, d.rc.y));
        high = Vec(std::max(high.x, d.rc.x), std::max(high.y, d.rc.y));
      }
    if (_box.periodic())
    {
      low = Vec(-0.5*_box.a().x, -0.5*_box.b().y);
      high = -low;
    }
    if (all.empty())
      low = high = Vec();
    _corner = low;
    _nx = std::max(1, std::min(200, static_cast<int>((high.x - low.x)/_reach)));
    _ny = std::max(1, std::min(200, static_cast<int>((high.y - low.y)/_reach)));
    _dx = std::max(1e-12, (high.x - low.x)/_nx);
    _dy = std::max(1e-12, (high.y - low.y)/_ny);
    _bins.resize(_nx*_ny);
    for (const Entry& e : all)
    {
      const int i = std::min(_nx - 1, std::max(0, static_cast<int>((e.r.x - low.x)/_dx)));
      const int j = std::min(_ny - 1, std::max(0, static_cast<int>((e.r.y - low.y)/_dy)));
      _bins[j*_nx + i].push_back(e);
    }
  }

  FlowField::Sample FlowField::at(const Vec& r) const
  {
    // Bins to look at in one direction, each of them once
    auto range = [this](double x, double low, double d, int n)
    {
      std::vector<int> bins;
      const int first = static_cast<int>(std::floor((x - _reach - low)/d)), last = static_cast<int>(std::floor((x + _reach - low)/d));
      if (_box.periodic())
        for (int k = first; k <= last && k < first + n; k++)
          bins.push_back(((k % n) + n) % n);
      else
        for (int k = std::max(0, std::min(n - 1, first)); k <= std::max(0, std::min(n - 1, last)); k++)
          bins.push_back(k);
      return bins;
    };
    double weight = 0.0, covered = 0.0;
    Vec slope, sum, dx, dy;                              // sums of w, grad w, w v, dw/dx v and dw/dy v
    const double c = 0.5/(_width*_width);
    for (int j : range(r.y, _corner.y, _dy, _ny))
      for (int i : range(r.x, _corner.x, _dx, _nx))
        for (const Entry& e : _bins[j*_nx + i])
        {
          const Vec d = _box.min_image(e.r - r);
          if (d.len2() > _reach*_reach)
            continue;
          const double w = std::exp(-c*d.len2());
          const Vec g = (2.0*c*w)*d;                     // gradient with respect to r
          weight += w;
          covered += w*e.area;
          slope += g;
          sum += w*e.v;
          dx += g.x*e.v;
          dy += g.y*e.v;
        }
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
