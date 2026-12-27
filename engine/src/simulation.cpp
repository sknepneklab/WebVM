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
    constexpr double most_shear = 0.05;   // strain in one step
    constexpr const char* no_wounds = "The active vertex model cannot have wounds. The cells always fill the box.";
    constexpr const char* no_fusion = "Two cells of the active vertex model cannot fuse. Every cell is made from one centre.";
  }

  Simulation::Simulation() : _forces{_tissue}, _topology{_tissue}, _centre_model{_tissue, _topology}
  {
    _forces.add("area");
    _forces.add("perimeter");
    _forces.add("margin");
    _forces.add("propulsion");
    _forces.add("nematic");
    _forces.add("repulsion");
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
    _shear.reset();
    _relaxing = false;
    _centre_model.enabled = false;
    _forces.use_centres(false);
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

  void Simulation::move_centres(bool centres)
  {
    if (centres == _centre_model.enabled)
      return;
    if (centres)
    {
      if (_shear.settings().mode != Shear::Mode::Off)
        throw std::invalid_argument("The active vertex model cannot be sheared.");
      _centre_model.start();
      _driver = JunctionDriver();
    }
    _centre_model.enabled = centres;
    _forces.use_centres(centres);
    changed(true);
  }

  //! Refuse what makes no sense if the vertices follow from the centres.
  bool Simulation::only_vertices(const char* what)
  {
    if (_centre_model.enabled)
      _message = what;
    return !_centre_model.enabled;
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
    if (_wet.enabled && !only_vertices("Wet friction acts between vertices. The active vertex model does not have it."))
      return 0;
    if (_shear.quasistatic())
      return run_quasistatic(n);
    // Velocities of cells are averages over the last few steps. In a single step a very short junction can flutter.
    const int start = std::max(0, n - 10);
    Centres before;
    const double began = _time;
    double since = _time;
    const bool myosin = has_myosin(), viscous = _wet.enabled;
    int done = 0;
    auto measure_shear = [&]
    {
      if (viscous)
      {
        // The stored velocities are those of the last step. The stress of friction has to belong to this moment.
        _forces.compute();
        _wet.solve(_tissue, _integrator.friction, _topology.version(), _shear.rate());
      }
      _forces.compute_stress();
      _wet.add_stress(_tissue, _shear.rate());
      _shear.take_stress(mean_stress().xy);
    };
    if (_shear.wants_stress())
      measure_shear();
    while (done < n)
    {
      if (done == start)
      {
        before = centres();
        since = _time;
      }
      double dt = _shear.time_step(_integrator.dt);
      const double old_strain = _tissue.box().strain();
      const double strain = _shear.advance(old_strain, dt), change = strain - old_strain;
      if (std::fabs(change) > most_shear)
      {
        _message = "The tissue is sheared too fast for this time step.";
        break;
      }
      if (_shear.moving())                          // first the shear, then the vertices move from there
      {
        _tissue.shear(strain);
        _tissue.update_geometry();
      }
      _forces.compute();
      if (_centre_model.enabled)
      {
        const std::uint32_t version = _topology.version();
        _centre_model.gather();
        dt = _centre_model.time_step(_integrator.friction, dt, 0.25*max_move*_cell_size);
        _message = _centre_model.step(_integrator.friction, _integrator.temperature, dt, max_move*_cell_size, _rng);
        if (_topology.version() != version)            // junctions have flipped on the way
          fill_junctions();
      }
      else
        _message = _integrator.step(_tissue, _wet, _topology.version(), _driver, _growth, _constraints, _rng, max_move*_cell_size, dt, change/dt);
      if (!_message.empty())
        break;
      if (!_centre_model.enabled)
        _tissue.update_geometry();
      _forces.advance(dt, _rng);
      if (myosin)
      {
        _forces.compute_stress();
        if (viscous && _myosin.viscous)
          _wet.add_stress(_tissue, _shear.rate());
        if (_myosin.feedback)
          _myosin.step(_tissue, dt, _topology.version());
      }
      _growth.step(_tissue, dt);
      if (_centre_model.enabled)
        remove_shrunken_cells();
      else
        flip_and_close(_driver.step(_tissue, _topology, dt));
      _flow.step(_tissue, dt);
      _graner.step(_tissue, dt);
      _time += dt;
      _steps++;
      done++;
      if (_shear.wants_stress())
        measure_shear();
      if (done % check_every == 0 || done == n)
      {
        if (outline_crossed())
        {
          _message = "The edge of the tissue has crossed itself.";
          break;
        }
      }
    }
    if (done > start && _time > began)
      measure_velocities(before, _time - since);
    return done;
  }

  //! Flip short junctions and close wounds. New junctions get myosin from the stress before the flip, as in AJM.
  void Simulation::flip_and_close(bool driven)
  {
    if (_topology.step() || driven)
    {
      _constraints.reset();
      fill_junctions();
    }
  }

  void Simulation::fill_junctions()
  {
    if (_myosin.unfilled(_tissue))
      _myosin.fill(_tissue);
  }

  //! Active vertex model: a cell that is being removed goes when its preferred area has reached zero.
  void Simulation::remove_shrunken_cells()
  {
    std::vector<FH> gone;
    for (FH fh : _tissue.faces())
      if (fh->data().leaving && !(fh->data().size > 0.0))
        gone.push_back(fh);
    if (gone.empty())
      return;
    _centre_model.remove(gone);
    fill_junctions();
    _flow.skip(_tissue);
    _graner.skip(_tissue);
  }

  Simulation::Centres Simulation::centres()
  {
    Centres c;
    c.strain = _tissue.box().strain();
    for (FH fh : _tissue.faces())
    {
      c.r.resize(fh.idx() + 1);
      c.r[fh.idx()] = fh->data().rc;
    }
    return c;
  }

  //! Velocities relative to the shear of the box
  void Simulation::measure_velocities(const Centres& before, double time)
  {
    for (FH fh : _tissue.faces())
      if (fh->is_cell())
        fh->data().vel = fh.idx() < static_cast<int>(before.r.size()) ? (1.0/time)*displacement(_tissue.box(), before.r[fh.idx()], before.strain, fh->data().rc) : Vec();
  }

  // -------------------------------------------------------- states at rest

  void Simulation::set_shear(const Shear::Settings& settings)
  {
    if (settings.mode != Shear::Mode::Off && !_tissue.box().periodic())
      throw std::invalid_argument("Only a periodic tissue can be sheared.");
    if (settings.mode != Shear::Mode::Off && _centre_model.enabled)
      throw std::invalid_argument("The active vertex model cannot be sheared.");
    if (settings.mode == Shear::Mode::Quasistatic && !(settings.step <= most_shear))
      throw std::invalid_argument("The steps of the strain are too large.");
    const bool was = _shear.quasistatic();
    _shear.set(settings, _tissue.box().strain());
    if (was && !_shear.quasistatic())
      _topology.limit_flips(0);
    if (_shear.quasistatic() && !was)
    {
      _rest = Sheared();
      _relaxing = false;
    }
  }

  //! The scales follow from the energy: k_P has the dimension of a stiffness, and so has k_A times an area.
  void Simulation::begin_relaxing()
  {
    double kA = 0.0, kP = 0.0;
    for (int type = 0; type <= _most_type; type++)
    {
      kA = std::max(kA, _forces.get("area").get("k", type));
      kP = std::max(kP, _forces.get("perimeter").get("k", type));
    }
    const double area = _cell_size*_cell_size, stiffness = std::max(1e-12, kP + kA*area);
    _relaxer.start(_tissue, stiffness, _cell_size);
    if (_centre_model.enabled)
      stop_cells();
    _topology.limit_flips(2);                       // there, and back if that was not better
  }

  void Simulation::stop_cells()
  {
    for (FH fh : _tissue.faces())
      fh->data().vel = Vec();
  }

  void Simulation::relax_once()
  {
    if (_centre_model.enabled)
    {
      _relaxer.step(_tissue, _centre_model, 0.1*_cell_size);
      if (_myosin.unfilled(_tissue))
        _forces.compute_stress();
      fill_junctions();
      return;
    }
    _relaxer.step(_tissue, _constraints, 0.1*_cell_size);
    _tissue.update_geometry();
    if (_myosin.unfilled(_tissue))
      _forces.compute_stress();
    flip_and_close(false);
  }

  bool Simulation::relax(int most)
  {
    const int usual = _relaxer.most;
    _relaxer.most = most;
    begin_relaxing();
    auto done = [&]
    {
      _forces.compute();
      if (!_centre_model.enabled)
        return _relaxer.done(_tissue, _constraints);
      _centre_model.gather();
      return _relaxer.done(_tissue);
    };
    while (!done())
      relax_once();
    _relaxer.most = usual;
    _topology.limit_flips(0);
    for (VH vh : _tissue.vertices())
      vh->data().vel = Vec();
    if (_centre_model.enabled)
      stop_cells();
    _relaxing = false;
    _flow.skip(_tissue);
    _graner.skip(_tissue);
    refresh();
    return _relaxer.at_rest();
  }

  int Simulation::run_quasistatic(int n)
  {
    for (int type = 0; type <= _most_type; type++)
      if (_forces.get("propulsion").get("f", type) != 0.0)
      {
        _message = "Cells that push themselves never come to rest. Shear the tissue at a steady rate instead.";
        return 0;
      }
    int done = 0;
    while (done < n)
    {
      if (!_relaxing)
      {
        begin_relaxing();
        _relaxing = true;
      }
      _forces.compute();
      if (!_relaxer.done(_tissue, _constraints))
      {
        relax_once();
        _steps++;
        done++;
        continue;
      }
      // At rest. Take down how things are, and go on to the next strain.
      _forces.compute_stress();
      for (FH fh : _tissue.faces())
        fh->data().viscous = SymTensor();
      const double strain = _tissue.box().strain(), step = _rest.rate > 0.0 ? strain - _rest.strain : 0.0;
      _rest.strain = strain;
      _rest.rate = 1.0;
      _rest.stress = mean_stress();
      _rest.energy = _forces.energy();
      _rest.iterations = _relaxer.iterations();
      _rest.given_up += !_relaxer.at_rest();
      if (step > 0.0)
      {
        measure_velocities(_rest_centres, step);
        _flow.step(_tissue, step);
        _graner.step(_tissue, step);
        _growth.step(_tissue, step);
        _time += step;
      }
      _rest_centres = centres();
      _tissue.shear(strain + _shear.settings().step);
      _tissue.update_geometry();
      _relaxing = false;
      _steps++;
      done++;
    }
    return done;
  }

  SymTensor Simulation::mean_stress()
  {
    SymTensor sum;
    double area = 0.0;
    for (FH fh : _tissue.faces())
      if (fh->is_cell())
      {
        const auto& d = fh->data();
        sum += d.area*d.stress;
        sum += d.area*d.viscous;
        area += d.area;
      }
    return area > 0.0 ? (1.0/area)*sum : SymTensor();
  }

  Simulation::Sheared Simulation::sheared()
  {
    if (_shear.quasistatic() && _rest.rate > 0.0)
      return _rest;
    Sheared now;
    now.strain = _tissue.box().strain();
    now.rate = _shear.rate();
    now.stress = mean_stress();
    now.energy = _forces.energy();
    return now;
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
    _wet.add_stress(_tissue, _shear.rate());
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
      _relaxing = false;
      refresh();
      _flow.skip(_tissue);
      _graner.skip(_tissue);
    }
    return ok;
  }

  bool Simulation::ablate_junction(int edge)
  {
    _message.clear();
    return only_vertices(no_wounds) && changed(_topology.ablate_junction(edge, _message));
  }

  bool Simulation::ablate_cells(const std::vector<int>& cells)
  {
    _message.clear();
    return only_vertices(no_wounds) && changed(_topology.ablate_cells(cells, _message));
  }

  bool Simulation::remove_cells(const std::vector<int>& cells)
  {
    _message.clear();
    if (_shear.quasistatic())
    {
      _message = "A cell needs time to leave, and no time passes in quasi-static shear.";
      return false;
    }
    if (_centre_model.enabled)
    {
      int staying = 0;
      for (FH fh : _tissue.faces())
        staying += !fh->data().leaving && std::find(cells.begin(), cells.end(), fh.idx()) == cells.end();
      if (staying < 16 && !only_vertices("At least 16 cells must stay in the active vertex model."))
        return false;
    }
    return changed(_topology.remove_cells(cells, _message));
  }

  bool Simulation::fuse_cells(const std::vector<int>& cells)
  {
    _message.clear();
    return only_vertices(no_fusion) && changed(_topology.fuse_cells(cells, _message));
  }

  bool Simulation::fuse_across(int edge)
  {
    _message.clear();
    if (!only_vertices(no_fusion))
      return false;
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
    std::vector<FH> parts;
    for (int id : cells)
    {
      const double goal = _tissue.face(id).valid() ? _tissue.face(id)->data().goal : 1.0;
      FH fresh = _topology.divide_cell(id, nullptr, nullptr, _message);
      if (!fresh.valid())
        continue;
      any = true;
      start_daughter(fresh, goal, grow);
      start_daughter(_tissue.face(id), goal, grow);
      parts.push_back(_tissue.face(id));
      parts.push_back(fresh);
    }
    if (any && _centre_model.enabled)
      _centre_model.divided(parts);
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
    if (_centre_model.enabled)
      _centre_model.divided({_tissue.face(id), fresh});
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
    if (_shear.quasistatic())
    {
      _message = "Pushing a junction takes time, and no time passes in quasi-static shear.";
      return false;
    }
    if (!only_vertices("The vertices follow from the centres of the cells, so a junction cannot be pushed."))
      return false;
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
