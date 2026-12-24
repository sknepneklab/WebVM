// Random numbers.
//
// Derived from AJM's rng (Rastko Sknepnek), with the same generator. The
// distributions are written out because those of the standard library may
// differ between compilers, and a run should repeat in any browser.

#pragma once

#include <cmath>
#include <cstdint>
#include <random>

namespace webvm
{

  class RNG
  {
    public:

      explicit RNG(std::uint32_t seed = 1) : _generator{seed} { }

      //! Uniform in [0, 1)
      double drnd() { return static_cast<double>(_generator() >> 11)*0x1.0p-53; }

      //! Uniform integer in [0, n)
      int lrnd(int n) { return static_cast<int>(n*drnd()); }

      //! Gaussian with zero mean and unit variance
      double gauss_rng()
      {
        if (_has_spare)
        {
          _has_spare = false;
          return _spare;
        }
        double u, v, s;
        do
        {
          u = 2.0*drnd() - 1.0;
          v = 2.0*drnd() - 1.0;
          s = u*u + v*v;
        } while (s >= 1.0 || s == 0.0);
        const double c = std::sqrt(-2.0*std::log(s)/s);
        _spare = v*c;
        _has_spare = true;
        return u*c;
      }

    private:

      std::mt19937_64 _generator;
      double _spare = 0.0;
      bool _has_spare = false;
  };

}
