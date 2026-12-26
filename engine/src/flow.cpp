#include "flow.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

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
      low = Vec(-0.5*_box.lx(), -0.5*_box.ly());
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
    double weight = 0.0, covered = 0.0;
    Vec slope, sum, dx, dy;                              // sums of w, grad w, w v, dw/dx v and dw/dy v
    const double c = 0.5/(_width*_width);
    // Bins within reach. In a periodic box they can lie in a copy of it, and copies in other rows are shifted by the shear.
    auto range = [this](double x, double low, double d, int n)
    {
      int first = static_cast<int>(std::floor((x - _reach - low)/d)), last = static_cast<int>(std::floor((x + _reach - low)/d));
      if (!_box.periodic())
      {
        first = std::max(0, std::min(n - 1, first));
        last = std::max(0, std::min(n - 1, last));
      }
      return std::make_pair(first, last);
    };
    auto copy = [](int k, int n) { return k >= 0 ? k/n : -((n - 1 - k)/n); };
    const auto [j0, j1] = range(r.y, _corner.y, _dy, _ny);
    for (int j = j0; j <= j1; j++)
    {
      const int row = copy(j, _ny);
      const auto [i0, i1] = range(r.x - row*_box.tilt(), _corner.x, _dx, _nx);
      for (int i = i0; i <= i1; i++)
      {
        const int column = copy(i, _nx);
        const Vec shift(column*_box.lx() + row*_box.tilt(), row*_box.ly());
        for (const Entry& e : _bins[(j - row*_ny)*_nx + i - column*_nx])
        {
          const Vec d = e.r + shift - r;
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
      }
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
