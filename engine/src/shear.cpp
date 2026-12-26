#include "shear.hpp"

#include <stdexcept>

namespace webvm
{

  void Shear::set(const Settings& s, double strain)
  {
    if (!(s.amplitude > 0.0) || !(s.period > 0.0) || !(s.step > 0.0) || !std::isfinite(s.rate) || !std::isfinite(s.amplitude + s.period + s.step))
      throw std::invalid_argument("The amplitude, the period and the step of the strain must be positive.");
    const Settings old = _settings;
    _settings = s;
    if (s.mode != Mode::Oscillating)
      return;
    if (old.mode != Mode::Oscillating)
    {
      _middle = strain;
      _cycle = Cycle();
      _last_loop.clear();
      begin_cycle(0.0);
    }
    else if (s.period != old.period || s.amplitude != old.amplitude)
      measure_again();
  }

  void Shear::measure_again()
  {
    _cycle = Cycle();
    _last_loop.clear();
    begin_cycle(_place > 0 ? phase() : 0.0);        // finish the cycle without measuring it
  }

  void Shear::begin_cycle(double from)
  {
    _from = from < 1.0 ? from : 0.0;
    _whole = _from == 0.0;
    if (_whole)
      _amplitude = _settings.amplitude;
    _place = _steps = 0;
    _stride = 1;
    _taken = -1;
    _sin = _cos = 0.0;
    _loop.clear();
  }

  double Shear::time_step(double dt)
  {
    if (_settings.mode != Mode::Oscillating)
      return dt;
    if (_place == 0)
    {
      _stride = std::max(3, static_cast<int>(std::ceil(_settings.period/(samples*dt) - 1e-9)));
      _steps = _whole ? samples*_stride : std::max(1, static_cast<int>(std::ceil((1.0 - _from)*samples*_stride)));
    }
    return (1.0 - _from)*_settings.period/_steps;
  }

  double Shear::advance(double strain, double dt)
  {
    if (_settings.mode == Mode::Steady)
      return strain + _settings.rate*dt;
    if (_settings.mode != Mode::Oscillating)
      return strain;
    _place++;
    if (_place < _steps)
      return _middle + _amplitude*std::sin(2.0*M_PI*phase());
    if (!_whole)
      begin_cycle(0.0);
    return _middle;                                 // a full cycle ends once its last stress has been taken
  }

  double Shear::rate() const
  {
    if (_settings.mode == Mode::Steady)
      return _settings.rate;
    if (_settings.mode == Mode::Oscillating)
      return _amplitude*2.0*M_PI/_settings.period*std::cos(2.0*M_PI*phase());
    return 0.0;
  }

  void Shear::take_stress(double stress)
  {
    _taken = _place;
    const double angle = 2.0*M_PI*_place/std::max(1, _steps);
    _loop.push_back(_middle + (_place < _steps ? _amplitude*std::sin(angle) : 0.0));
    _loop.push_back(stress);
    if (_place == 0)
    {
      _first = stress;
      return;
    }
    if (_place < _steps)
    {
      _sin += stress*std::sin(angle);
      _cos += stress*std::cos(angle);
      return;
    }
    // The strain is the same at both ends of a cycle. If the stress is not, it drifts. For a steady drift
    // the sum over the sines is known, and the one over the cosines vanishes.
    const double drift = stress - _first, c = 2.0/(samples*_amplitude);
    Cycle now;
    now.number = _cycle.number + 1;
    now.storage = c*(_sin + 0.5*drift/std::tan(M_PI/samples));
    now.loss = c*(_cos + 0.5*(stress + _first));
    const double size = std::hypot(now.storage, now.loss);
    if (_cycle.number > 0 && size > 0.0)
      now.change = std::hypot(now.storage - _cycle.storage, now.loss - _cycle.loss)/size;
    _cycle = now;
    _last_loop = _loop;
    begin_cycle(0.0);
    take_stress(stress);                            // it is also the first of the next cycle
  }

}
