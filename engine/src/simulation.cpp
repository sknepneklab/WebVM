#include "simulation.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace webvm
{

  namespace
  {
    constexpr double max_move = 0.1;      // furthest a vertex may move in one step, in cell sizes
    constexpr int check_every = 50;       // steps between looks at the outline
  }

  Simulation::Simulation() : _forces{_tissue}, _topology{_tissue}
  {
    _forces.add("area");
    _forces.add("perimeter");
    _forces.add("margin");
  }

  void Simulation::start()
  {
    _time = 0.0;
    _message.clear();
    _cell_size = std::sqrt(mean_area());
    _topology.reset();
    set_target(0, _cell_size*_cell_size, 3.7);
    set_t1_lengths(0.03, 0.045);
    refresh();
  }

  void Simulation::create_periodic(const TissueSpec& spec, std::uint32_t seed)
  {
    _rng = RNG(seed);
    build_periodic(_tissue, spec, _rng);
    start();
  }

  void Simulation::create_open(const TissueSpec& spec, std::uint32_t seed)
  {
    _rng = RNG(seed);
    build_open(_tissue, spec, _rng);
    start();
  }

  void Simulation::create(const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons, const Box& box, std::uint32_t seed)
  {
    _rng = RNG(seed);
    _tissue.build(points, polygons, box);
    start();
  }

  void Simulation::set_target(int type, double A0, double p0)
  {
    if (!(A0 > 0.0) || !(p0 >= 0.0) || !std::isfinite(A0) || !std::isfinite(p0))
      throw std::invalid_argument("A0 must be positive and p0 must not be negative.");
    for (FH fh : _tissue.faces())
      if (fh->is_cell() && fh->data().type == type)
      {
        auto& d = fh->data();
        d.A0 = d.size*A0;
        d.P0 = std::max(0.0, d.size*p0*std::sqrt(A0) - d.shared);
      }
  }

  void Simulation::set_t1_lengths(double min_length, double new_length)
  {
    if (!(min_length > 0.0) || !(new_length > min_length) || new_length > 0.5)
      throw std::invalid_argument("The length after a flip must exceed the length that triggers it, and stay below 0.5.");
    _topology.min_length = _constraints.min_length = min_length*_cell_size;
    _constraints.reset();
    _topology.new_length = new_length*_cell_size;
  }

  int Simulation::run(int n)
  {
    _message.clear();
    if (!(_integrator.dt > 0.0) || !(_integrator.friction > 0.0) || !(_integrator.temperature >= 0.0))
    {
      _message = "The time step and the friction must be positive, and the noise must not be negative.";
      return 0;
    }
    int done = 0;
    while (done < n)
    {
      _forces.compute();
      _message = _integrator.step(_tissue, _constraints, _rng, max_move*_cell_size);
      if (!_message.empty())
        break;
      _tissue.update_geometry();
      _forces.advance(_integrator.dt, _rng);
      if (_topology.step())
        _constraints.reset();
      _time += _integrator.dt;
      done++;
      if (done % check_every == 0 || done == n)
      {
        if (outline_crossed())
        {
          _message = "The edge of the tissue has crossed itself.";
          break;
        }
      }
    }
    return done;
  }

  //! Look for an outline that runs through itself. The constraints prevent it, unless a vertex moves too fast.
  bool Simulation::outline_crossed()
  {
    for (FH fh : _tissue.faces())
      if (fh->is_outside() && _tissue.crosses_itself(fh))
        return true;
    return false;
  }

  void Simulation::refresh()
  {
    _tissue.update_geometry();
    _forces.compute();
    _forces.compute_stress();
  }

  bool Simulation::ablate_junction(int edge)
  {
    _message.clear();
    const bool ok = _topology.ablate_junction(edge, _message);
    if (ok)
    {
      _constraints.reset();
      refresh();
    }
    return ok;
  }

  bool Simulation::ablate_cells(const std::vector<int>& cells)
  {
    _message.clear();
    const bool ok = _topology.ablate_cells(cells, _message);
    if (ok)
    {
      _constraints.reset();
      refresh();
    }
    return ok;
  }

  bool Simulation::fuse_cells(int edge)
  {
    _message.clear();
    const bool ok = _topology.fuse_cells(edge, _message);
    if (ok)
    {
      _constraints.reset();
      refresh();
    }
    return ok;
  }

  double Simulation::mean_area()
  {
    double area = 0.0;
    int n = 0;
    for (FH fh : _tissue.faces())
      if (fh->is_cell())
      {
        area += fh->data().area;
        n++;
      }
    return n > 0 ? area/n : 0.0;
  }

  int Simulation::num_cells()
  {
    int n = 0;
    for (FH fh : _tissue.faces())
      n += fh->is_cell();
    return n;
  }

  int Simulation::num_wounds()
  {
    int n = 0;
    for (FH fh : _tissue.faces())
      n += fh->is_wound();
    return n;
  }

  int Simulation::num_folded()
  {
    int n = 0;
    for (FH fh : _tissue.faces())
      n += !fh->is_outside() && (_tissue.crosses_itself(fh) || (fh->is_cell() && !(fh->data().area > 0.0)));
    return n;
  }

}
