// Two-dimensional vectors.
//
// Derived from AJM's vec.hpp (Rastko Sknepnek). A Vec here never knows about
// the simulation box: AJM wrapped the result of every arithmetic operation
// back into the box, which also wrapped forces, velocities and unit vectors.
// Periodic images are now handled only by Box, and only for positions.

#pragma once

#include <cmath>

namespace webvm
{

  struct Vec
  {
    double x = 0.0;
    double y = 0.0;

    Vec() = default;
    Vec(double x_, double y_) : x{x_}, y{y_} { }

    double len2() const { return x*x + y*y; }
    double len() const { return std::sqrt(x*x + y*y); }

    //! Unit vector; the zero vector stays zero.
    Vec unit() const
    {
      const double l = len();
      return (l > 0.0) ? Vec(x/l, y/l) : Vec();
    }

    //! Rotation by +90 degrees, i.e. e_z x v.
    Vec ez_cross_v() const { return Vec(-y, x); }

    Vec& operator+=(const Vec& v) { x += v.x; y += v.y; return *this; }
    Vec& operator-=(const Vec& v) { x -= v.x; y -= v.y; return *this; }
    Vec& operator*=(double c) { x *= c; y *= c; return *this; }
  };

  inline Vec operator+(const Vec& a, const Vec& b) { return Vec(a.x + b.x, a.y + b.y); }
  inline Vec operator-(const Vec& a, const Vec& b) { return Vec(a.x - b.x, a.y - b.y); }
  inline Vec operator-(const Vec& a) { return Vec(-a.x, -a.y); }
  inline Vec operator*(double c, const Vec& v) { return Vec(c*v.x, c*v.y); }
  inline Vec operator*(const Vec& v, double c) { return Vec(c*v.x, c*v.y); }
  inline double dot(const Vec& a, const Vec& b) { return a.x*b.x + a.y*b.y; }
  inline double cross(const Vec& a, const Vec& b) { return a.x*b.y - a.y*b.x; }

  //! True if the segments a-b and c-d cross at an inner point of both.
  inline bool segments_cross(const Vec& a, const Vec& b, const Vec& c, const Vec& d)
  {
    return cross(b - a, c - a)*cross(b - a, d - a) < 0.0 && cross(d - c, a - c)*cross(d - c, b - c) < 0.0;
  }

  //! Symmetric 2x2 tensor.
  struct SymTensor
  {
    double xx = 0.0;
    double xy = 0.0;
    double yy = 0.0;

    double trace() const { return xx + yy; }
    SymTensor& operator+=(const SymTensor& t) { xx += t.xx; xy += t.xy; yy += t.yy; return *this; }

    //! Unit vector along the eigenvector with the largest eigenvalue. Its sign has no meaning.
    Vec axis() const
    {
      const double angle = 0.5*std::atan2(2.0*xy, xx - yy);
      return Vec(std::cos(angle), std::sin(angle));
    }
  };

  inline SymTensor operator*(double c, const SymTensor& t) { return SymTensor{c*t.xx, c*t.xy, c*t.yy}; }
  inline Vec operator*(const SymTensor& t, const Vec& v) { return Vec(t.xx*v.x + t.xy*v.y, t.xy*v.x + t.yy*v.y); }
  inline SymTensor outer(const Vec& v) { return SymTensor{v.x*v.x, v.x*v.y, v.y*v.y}; }

}
