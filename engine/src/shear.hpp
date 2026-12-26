// Shear of a periodic tissue, x -> x + gamma y, in time.
//
// Steady and oscillating shear work as in Tong et al., PLoS Comput. Biol. 18,
// e1010135 (2022) and Phys. Rev. Research 5, 013143 (2023): in every step the
// box and all vertices are first deformed together, and then the vertices move. So
// friction with the surface is friction with a surface that deforms as well.
// This is the same as adding the flow gamma' y to the velocity along x.
//
// In quasi-static shear the tissue comes to rest after each small step of the
// strain (relaxer.hpp), as in Huang et al., Phys. Rev. Lett. 128, 178001 (2022).
// Then there is no time, and the strain takes its place as the clock.

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace webvm
{

  class Shear
  {
    public:

      enum class Mode { Off, Oscillating, Steady, Quasistatic };

      struct Settings
      {
        Mode mode = Mode::Off;
        double amplitude = 0.01, period = 50.0;     //!< Oscillating: gamma = amplitude sin(2 pi t/period)
        double rate = 0.01;                         //!< Steady: d gamma/dt
        double step = 0.002;                        //!< Quasi-static: change of the strain between two states at rest
      };

      //! The complex modulus over one cycle, G' + i G'', from the part of the stress that oscillates with the strain.
      struct Cycle
      {
        int number = 0;                             //!< Cycles measured since the last change; 0 if there is none yet
        double storage = 0.0, loss = 0.0;
        double change = 1.0;                        //!< How much this cycle differs from the one before, relative to |G|
      };

      //! Forget everything, for a new tissue.
      void reset() { *this = Shear(); }

      //! The strain is that of the box now. Shear always goes on from there.
      /*! While it oscillates, a new period counts at once and a new amplitude from the next cycle on. */
      void set(const Settings& settings, double strain);
      const Settings& settings() const { return _settings; }

      //! Forget the moduli, because something else about the tissue has changed. The present cycle does not count.
      void measure_again();

      bool moving() const { return _settings.mode == Mode::Oscillating || _settings.mode == Mode::Steady; }
      bool quasistatic() const { return _settings.mode == Mode::Quasistatic; }

      //! Length of the next time step. The steps of an oscillation have to fill a cycle, and there are at least 120.
      double time_step(double dt);

      //! Strain at the end of a step whose length time_step() has given.
      double advance(double strain, double dt);

      double middle() const { return _middle; }     //!< Strain about which it oscillates
      double phase() const { return _from + (1.0 - _from)*_place/std::max(1, _steps); }      //!< From 0 to 1 within a cycle

      //! The rate at this moment.
      double rate() const;

      //! Does the oscillation need the stress now? Ask before the first step and after every other.
      bool wants_stress() const { return _settings.mode == Mode::Oscillating && _whole && _place % _stride == 0 && _place != _taken; }
      void take_stress(double stress);
      const Cycle& cycle() const { return _cycle; }

      //! Strain and stress in turn: over the last full cycle, and over the present one so far.
      const std::vector<double>& last_loop() const { return _last_loop; }
      const std::vector<double>& loop() const { return _loop; }

    private:

      static constexpr int samples = 40;            // of the stress, per cycle

      void begin_cycle(double from);

      Settings _settings;
      double _amplitude = 0.01;                     //!< Of the present cycle
      double _middle = 0.0;                         //!< Strain about which it oscillates
      double _from = 0.0;                           //!< Phase at which this cycle starts, from 0 to 1. Not zero after a change
      int _place = 0, _steps = 0, _stride = 1;      //!< Steps done and to do in this cycle, and steps between two samples
      bool _whole = false;                          //!< Is this a full cycle, which can be measured?
      int _taken = -1;                              //!< Place of the last sample
      double _first = 0.0, _sin = 0.0, _cos = 0.0;
      Cycle _cycle;
      std::vector<double> _loop, _last_loop;
  };

}
