// Simulation box.
//
// Derived from AJM's box.hpp (Rastko Sknepnek); the images of a sheared box
// follow ActiveLoops. A default-constructed box is open: min_image() and
// wrap() then return their argument unchanged.
//
// A periodic box is a rectangle around the origin that can be sheared along x.
// Its lattice vectors are (Lx, 0) and (gamma Ly, Ly), where gamma is the strain.
// These are Lees-Edwards boundaries: positions stay inside the rectangle, and
// the copies above and below it slide past. Only the shift modulo Lx matters
// for the images, so gamma can grow without limit.

#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "vec.hpp"

namespace webvm
{

  class Box
  {
    public:

      Box() = default;
      Box(double lx, double ly, double strain = 0.0) : _periodic{true}, _lx{lx}, _ly{ly}
      {
        if (!(lx > 0.0) || !(ly > 0.0))
          throw std::invalid_argument("Both sides of the box must be positive.");
        set_strain(strain);
      }

      bool periodic() const { return _periodic; }
      double area() const { return _lx*_ly; }
      double lx() const { return _lx; }
      double ly() const { return _ly; }

      //! How far the box has been sheared in total.
      double strain() const { return _strain; }
      //! Shift of the copy above the box, between -Lx/2 and Lx/2.
      double tilt() const { return _tilt; }

      void set_strain(double strain)
      {
        if (!std::isfinite(strain*_ly))
          throw std::invalid_argument("The strain is not a finite number.");
        _strain = strain;
        _tilt = _periodic ? std::remainder(strain*_ly, _lx) : 0.0;
        // Nothing shorter than half the shortest lattice vector has a shorter copy.
        double shortest2 = _lx*_lx;
        for (int row = 1; row*_ly < _lx; row++)
        {
          const double x = std::remainder(row*_tilt, _lx), y = row*_ly;
          shortest2 = std::min(shortest2, x*x + y*y);
        }
        _safe2 = 0.25*std::min(shortest2, _tilt*_tilt + _ly*_ly);
      }

      //! Shortest periodic copy of a displacement.
      Vec min_image(const Vec& d) const
      {
        if (!_periodic)
          return d;
        const Vec r = wrap(d);
        return _tilt == 0.0 || r.len2() <= _safe2 ? r : closest(r);
      }

      //! Position folded back into the rectangle.
      Vec wrap(const Vec& r) const
      {
        if (!_periodic)
          return r;
        const double row = std::nearbyint(r.y/_ly), x = r.x - row*_tilt;
        return Vec(x - _lx*std::nearbyint(x/_lx), r.y - row*_ly);
      }

    private:

      //! Look through all rows of copies that can be closer.
      Vec closest(const Vec& r) const
      {
        Vec best = r;
        const double reach = r.len();
        for (double row = std::ceil((r.y - reach)/_ly); row*_ly <= r.y + reach; row += 1.0)
        {
          const double x = r.x - row*_tilt;
          const Vec d(x - _lx*std::nearbyint(x/_lx), r.y - row*_ly);
          if (d.len2() < best.len2())
            best = d;
        }
        return best;
      }

      bool _periodic = false;
      double _lx = 0.0, _ly = 0.0;
      double _strain = 0.0, _tilt = 0.0;
      double _safe2 = 0.0;
  };

}
