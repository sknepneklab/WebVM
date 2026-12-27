// Points sorted into bins, to find those close to a place without looking at all of them.

#pragma once

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "box.hpp"

namespace webvm
{

  //! T is what is known about each point besides its position.
  template<typename T>
  class Bins
  {
    public:

      struct Point
      {
        Vec r;                       //!< Inside the box, if it is periodic
        T what;
      };

      //! The reach is the largest distance that will be asked for.
      Bins(const Box& box, const std::vector<Point>& points, double reach) : _box{box}, _reach{reach}
      {
        Vec low(1e300, 1e300), high(-1e300, -1e300);
        for (const Point& p : points)
        {
          low = Vec(std::min(low.x, p.r.x), std::min(low.y, p.r.y));
          high = Vec(std::max(high.x, p.r.x), std::max(high.y, p.r.y));
        }
        if (_box.periodic())
        {
          low = Vec(-0.5*_box.lx(), -0.5*_box.ly());
          high = -low;
        }
        if (points.empty())
          low = high = Vec();
        _corner = low;
        _nx = std::max(1, std::min(200, static_cast<int>((high.x - low.x)/_reach)));
        _ny = std::max(1, std::min(200, static_cast<int>((high.y - low.y)/_reach)));
        _dx = std::max(1e-12, (high.x - low.x)/_nx);
        _dy = std::max(1e-12, (high.y - low.y)/_ny);
        _bins.resize(_nx*_ny);
        for (const Point& p : points)
        {
          const int i = std::min(_nx - 1, std::max(0, static_cast<int>((p.r.x - low.x)/_dx)));
          const int j = std::min(_ny - 1, std::max(0, static_cast<int>((p.r.y - low.y)/_dy)));
          _bins[j*_nx + i].push_back(p);
        }
      }

      //! Call body(what, d) for every copy of a point within reach of r. d points from r to it.
      template<typename Body>
      void near(const Vec& r, Body&& body) const
      {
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
            for (const Point& p : _bins[(j - row*_ny)*_nx + i - column*_nx])
            {
              const Vec d = p.r + shift - r;
              if (d.len2() <= _reach*_reach)
                body(p.what, d);
            }
          }
        }
      }

    private:

      const Box _box;
      const double _reach;
      int _nx = 1, _ny = 1;
      Vec _corner;
      double _dx = 1.0, _dy = 1.0;
      std::vector<std::vector<Point>> _bins;
  };

}
