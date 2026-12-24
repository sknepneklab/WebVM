// Simulation box.
//
// Derived from AJM's box.hpp (Rastko Sknepnek). The columns of h are the two
// lattice vectors. A default-constructed box is open: min_image() and wrap()
// then return their argument unchanged.

#pragma once

#include <cmath>
#include <stdexcept>

#include "vec.hpp"

namespace webvm
{

  class Box
  {
    public:

      Box() = default;
      Box(double lx, double ly) : Box(Vec(lx, 0.0), Vec(0.0, ly)) { }
      Box(const Vec& a, const Vec& b) : _periodic{true}, _a{a}, _b{b}
      {
        const double det = cross(a, b);
        if (!(det > 0.0))
          throw std::invalid_argument("The two box vectors must span a positive area.");
        _inv_xx = b.y/det;   _inv_xy = -b.x/det;
        _inv_yx = -a.y/det;  _inv_yy = a.x/det;
      }

      bool periodic() const { return _periodic; }
      double area() const { return _periodic ? cross(_a, _b) : 0.0; }
      Vec a() const { return _a; }
      Vec b() const { return _b; }

      //! Shortest periodic copy of a displacement (exact for boxes that are not strongly skewed).
      Vec min_image(const Vec& d) const
      {
        if (!_periodic)
          return d;
        double sx = _inv_xx*d.x + _inv_xy*d.y;
        double sy = _inv_yx*d.x + _inv_yy*d.y;
        sx -= std::nearbyint(sx);
        sy -= std::nearbyint(sy);
        return Vec(_a.x*sx + _b.x*sy, _a.y*sx + _b.y*sy);
      }

      //! Position folded back into the box, which is centred on the origin.
      Vec wrap(const Vec& r) const { return min_image(r); }

    private:

      bool _periodic = false;
      Vec _a, _b;
      double _inv_xx = 0.0, _inv_xy = 0.0, _inv_yx = 0.0, _inv_yy = 0.0;
  };

}
