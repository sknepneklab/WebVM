#include "simulation.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace webvm
{

  namespace
  {
    constexpr double max_move = 0.2;      // furthest a vertex may move in one step, in cell sizes
    constexpr int check_every = 50;       // steps between looks at the outline
  }

  Simulation::Simulation() : _forces{_tissue}, _topology{_tissue}
  {
    _forces.add("area");
    _forces.add("perimeter");
    _forces.add("margin");
    _forces.add("propulsion");
    _forces.add("nematic");
  }

  namespace
  {
    Vec random_direction(RNG& rng)
    {
      const double angle = 2.0*M_PI*rng.drnd();
      return Vec(std::cos(angle), std::sin(angle));
    }
  }

  void Simulation::start(std::uint32_t seed)
  {
    _time = 0.0;
    _steps = 0;
    _message.clear();
    _driver = JunctionDriver();
    _cell_size = std::sqrt(mean_area());
    _growth.cell_area = _cell_size*_cell_size;
    _targets.clear();
    _topology.reset();
    _wet.reset();
    // Directions have random numbers of their own, so that they do not change the noise of a passive run.
    RNG directions(seed ^ 0x9e3779b9u);
    for (FH fh : _tissue.faces())
      fh->data().n = random_direction(directions);
    set_target(0, _cell_size*_cell_size, 3.7);
    set_t1_lengths(0.03, 0.045);
    _most_type = 0;
    start_myosin(Myosin::Start::Even);
    _flow.start(_tissue);
    _graner.start(_tissue, _cell_size*_cell_size);
  }

  void Simulation::create_periodic(const TissueSpec& spec, std::uint32_t seed)
  {
    _rng = RNG(seed);
    build_periodic(_tissue, spec, _rng);
    start(seed);
  }

  void Simulation::create_open(const TissueSpec& spec, std::uint32_t seed)
  {
    _rng = RNG(seed);
    build_open(_tissue, spec, _rng);
    start(seed);
  }

  void Simulation::create(const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons, const Box& box, std::uint32_t seed)
  {
    _rng = RNG(seed);
    _tissue.build(points, polygons, box);
    start(seed);
  }

  void Simulation::set_target(int type, double A0, double p0)
  {
    if (!(A0 > 0.0) || !(p0 >= 0.0) || !std::isfinite(A0) || !std::isfinite(p0))
      throw std::invalid_argument("A0 must be positive and p0 must not be negative.");
    if (type < 0)
      throw std::invalid_argument("There is no such cell type.");
    if (type >= static_cast<int>(_targets.size()))
      _targets.resize(type + 1, target(0));
    _targets[type] = {A0, p0};
    for (FH fh : _tissue.faces())
      if (fh->is_cell())
        set_preferred(fh);
  }

  void Simulation::set_type(const std::vector<int>& cells, int type)
  {
    if (type < 0 || type > 100)
      throw std::invalid_argument("There is no such cell type.");
    for (int id : cells)
    {
      FH fh = _tissue.face(id);
      if (!fh.valid() || fh->erased || !fh->is_cell())
        throw std::invalid_argument("This cell no longer exists.");
      if (fh->data().type == type)
        continue;
      fh->data().type = type;
      set_preferred(fh);
      for (HE he : _tissue.around(fh))
        he->data().renew();                    // its myosin follows from the stress; see refresh
    }
    _most_type = std::max(_most_type, type);
    _myosin.reset();
    _topology.touch();
    refresh();
  }

  void Simulation::hold_outline(bool held)
  {
    for (VH vh : _tissue.vertices())
      vh->fixed = held && _tissue.on_outline(vh);
    _constraints.reset();
    _wet.reset();
  }

  void Simulation::start_myosin(Myosin::Start how)
  {
    _myosin.start(_tissue, how);
    refresh();
  }

  bool Simulation::has_myosin() const
  {
    for (int type = 0; type <= _most_type; type++)
      if (_myosin.m0[type] > 0.0)
        return true;
    return false;
  }

  const Simulation::Target& Simulation::target(int type) const
  {
    static const Target standard;
    if (_targets.empty())
      return standard;
    return type >= 0 && type < static_cast<int>(_targets.size()) ? _targets[type] : _targets[0];
  }

  void Simulation::set_preferred(FH cell)
  {
    auto& d = cell->data();
    const Target& t = target(d.type);
    d.A0 = d.size*t.A0;
    d.P0 = std::max(0.0, d.girth*t.p0*std::sqrt(t.A0) - d.shared);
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
    if (!(_integrator.dt > 0.0) || !(_integrator.friction >= 0.0) || !(_integrator.temperature >= 0.0) || (_integrator.friction == 0.0 && !_wet.enabled))
    {
      _message = "The time step must be positive, the noise must not be negative, and there must be friction.";
      return 0;
    }
    // Velocities of cells are averages over the last few steps. In a single step a very short junction can flutter.
    const int start = std::max(0, n - 10);
    std::vector<Vec> before;
    const bool myosin = has_myosin();
    int done = 0;
    while (done < n)
    {
      if (done == start)
        for (FH fh : _tissue.faces())
        {
          before.resize(fh.idx() + 1);
          before[fh.idx()] = fh->data().rc;
        }
      _forces.compute();
      _message = _integrator.step(_tissue, _wet, _topology.version(), _driver, _growth, _constraints, _rng, max_move*_cell_size);
      if (!_message.empty())
        break;
      _tissue.update_geometry();
      _forces.advance(_integrator.dt, _rng);
      if (myosin)
      {
        _forces.compute_stress();
        if (_wet.enabled && _myosin.viscous)
          _wet.add_stress(_tissue);
        if (_myosin.feedback)
          _myosin.step(_tissue, _integrator.dt, _topology.version());
      }
      _growth.step(_tissue, _integrator.dt);
      const bool driven = _driver.step(_tissue, _topology, _integrator.dt);
      if (_topology.step() || driven)
      {
        _constraints.reset();
        if (_myosin.unfilled(_tissue))
          _myosin.fill(_tissue);              // from the stress before the flip, as in AJM
      }
      _flow.step(_tissue, _integrator.dt);
      _graner.step(_tissue, _integrator.dt);
      _time += _integrator.dt;
      _steps++;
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
    if (done > start)
      measure_velocities(before, (done - start)*_integrator.dt);
    return done;
  }

  void Simulation::measure_velocities(const std::vector<Vec>& before, double time)
  {
    for (FH fh : _tissue.faces())
      if (fh->is_cell())
        fh->data().vel = (1.0/time)*_tissue.box().min_image(fh->data().rc - before[fh.idx()]);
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
    if (_myosin.unfilled(_tissue))
    {
      _forces.compute_stress();
      _myosin.fill(_tissue);
    }
    _forces.compute();
    _forces.compute_stress();
    _wet.add_stress(_tissue);
  }

  //! What has to follow every change made by hand.
  bool Simulation::changed(bool ok)
  {
    if (ok)
    {
      for (VH vh : _tissue.vertices())
      {
        if (vh->fixed && !_tissue.on_outline(vh))
          vh->fixed = false;                  // a new cell covers it
        vh->data().vel = Vec();               // not known until the next step
      }
      _constraints.reset();
      _wet.reset();
      refresh();
      _flow.skip(_tissue);
      _graner.skip(_tissue);
    }
    return ok;
  }

  bool Simulation::ablate_junction(int edge)
  {
    _message.clear();
    return changed(_topology.ablate_junction(edge, _message));
  }

  bool Simulation::ablate_cells(const std::vector<int>& cells)
  {
    _message.clear();
    return changed(_topology.ablate_cells(cells, _message));
  }

  bool Simulation::remove_cells(const std::vector<int>& cells)
  {
    _message.clear();
    return changed(_topology.remove_cells(cells, _message));
  }

  bool Simulation::fuse_cells(const std::vector<int>& cells)
  {
    _message.clear();
    return changed(_topology.fuse_cells(cells, _message));
  }

  bool Simulation::fuse_across(int edge)
  {
    _message.clear();
    EH eh = _tissue.edge(edge);
    if (!eh.valid() || eh->erased)
    {
      _message = "This junction no longer exists.";
      return false;
    }
    FH a = eh->he()->face(), b = eh->he()->pair()->face();
    if (!a->is_cell() || !b->is_cell())
    {
      _message = "Only two cells can fuse.";
      return false;
    }
    return changed(_topology.fuse_cells({a.idx(), b.idx()}, _message));
  }

  void Simulation::start_daughter(FH cell, double goal, bool grow)
  {
    set_preferred(cell);
    if (grow)
      cell->data().goal = goal;
  }

  bool Simulation::divide_cells(const std::vector<int>& cells, bool grow)
  {
    _message.clear();
    bool any = false;
    for (int id : cells)
    {
      const double goal = _tissue.face(id).valid() ? _tissue.face(id)->data().goal : 1.0;
      FH fresh = _topology.divide_cell(id, nullptr, nullptr, _message);
      if (!fresh.valid())
        continue;
      any = true;
      start_daughter(fresh, goal, grow);
      start_daughter(_tissue.face(id), goal, grow);
    }
    if (cells.empty())
      _message = "Nothing is selected.";
    return changed(any);
  }

  bool Simulation::divide_cell(int id, const Vec& through, const Vec& direction, bool grow)
  {
    _message.clear();
    const double goal = _tissue.face(id).valid() ? _tissue.face(id)->data().goal : 1.0;
    FH fresh = _topology.divide_cell(id, &through, &direction, _message);
    if (!fresh.valid())
      return false;
    start_daughter(fresh, goal, grow);
    start_daughter(_tissue.face(id), goal, grow);
    return changed(true);
  }

  bool Simulation::resize_cells(const std::vector<int>& cells, double factor)
  {
    _message.clear();
    constexpr double smallest = 0.1, largest = 10.0;
    if (!(factor > 0.0) || !std::isfinite(factor))
    {
      _message = "The factor must be positive.";
      return false;
    }
    bool any = false;
    for (int id : cells)
    {
      FH fh = _tissue.face(id);
      if (!fh.valid() || fh->erased || !fh->is_cell())
      {
        _message = "This cell no longer exists.";
        continue;
      }
      auto& d = fh->data();
      if (d.leaving)
      {
        _message = "This cell is being removed.";
        continue;
      }
      const double goal = std::min(largest, std::max(smallest, d.goal*factor));
      if (goal == d.goal)
      {
        _message = factor > 1.0 ? "This cell cannot grow any further." : "This cell cannot shrink any further.";
        continue;
      }
      d.goal = goal;
      any = true;
    }
    if (cells.empty())
      _message = "Nothing is selected.";
    return any;
  }

  bool Simulation::add_cell(int edge)
  {
    _message.clear();
    FH fresh = _topology.add_cell(edge, _cell_size*_cell_size, _message);
    if (!fresh.valid())
      return false;
    set_preferred(fresh);
    fresh->data().n = random_direction(_rng);
    return changed(true);
  }

  bool Simulation::drive_junction(int edge, double speed)
  {
    _message.clear();
    return _driver.start(_tissue, edge, speed*_cell_size, _message);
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
