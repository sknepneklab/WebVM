// The engine as a JavaScript class. See notes/engine.md for how to use it.
//
// Arrays are returned as views of the engine's memory. A view is valid until
// the next call to the engine, so copy it if you need it for longer.
//
// Functions that can be refused return "" on success and otherwise the reason,
// in words that can be shown to the user.

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "order.hpp"
#include "snapshot.hpp"

using namespace webvm;
using emscripten::val;

namespace
{
  template<typename T>
  val view(const std::vector<T>& v) { return val(emscripten::typed_memory_view(v.size(), v.data())); }

  std::string guarded(const std::function<void()>& body)
  {
    try
    {
      body();
      return "";
    }
    catch (const std::exception& e)
    {
      return e.what();
    }
  }

  double number(const val& options, const char* name, double fallback)
  {
    const val v = options[name];
    return v.isUndefined() ? fallback : v.as<double>();
  }

  std::string text(const val& options, const char* name, const char* fallback)
  {
    const val v = options[name];
    return v.isUndefined() ? fallback : v.as<std::string>();
  }

  class Engine
  {
    public:

      //! Options: boundary, cells, cellArea, aspect, lattice, shape, relax, seed.
      std::string create(val options)
      {
        return guarded([&]
        {
          TissueSpec spec;
          spec.cells = static_cast<int>(number(options, "cells", spec.cells));
          spec.cell_area = number(options, "cellArea", spec.cell_area);
          spec.aspect = number(options, "aspect", spec.aspect);
          spec.relax = static_cast<int>(number(options, "relax", spec.relax));
          spec.lattice = pick(text(options, "lattice", "random"), "random", Lattice::Random, "hexagonal", Lattice::Hexagonal);
          spec.shape = pick(text(options, "shape", "disc"), "disc", Shape::Disc, "rectangle", Shape::Rectangle);
          const auto seed = static_cast<std::uint32_t>(number(options, "seed", 1));
          if (pick(text(options, "boundary", "periodic"), "periodic", true, "open", false))
            _sim.create_periodic(spec, seed);
          else
            _sim.create_open(spec, seed);
          _ready = true;
          _snapshot = Snapshot();
          _snapshot.update_connectivity(_sim);
          _version = _sim.topology().version();
          _snapshot.update_positions(_sim);
        });
      }

      //! What moves: the "vertices", or the "centres" of the cells; see Simulation::move_centres. A new tissue starts with the vertices.
      std::string set_model(const std::string& moves)
      {
        return guarded([&]
        {
          const bool centres = pick(moves, "centres", true, "vertices", false);
          if (!_ready)
            throw std::invalid_argument("There is no tissue yet.");
          _sim.move_centres(centres);
          update();
        });
      }

      std::string set_target(int type, double A0, double p0)
      {
        return guarded([&] { _sim.set_target(type, A0, p0); });
      }

      //! Change the type of cells. All cells start as type 0. The others count as active.
      std::string set_types(val ids, int type)
      {
        return guarded([&]
        {
          _sim.set_type(list(ids), type);
          update();
        });
      }

      //! Ids of the cells in a crescent, see region.hpp. Lengths are in units of the radius of the tissue.
      val crescent(double outer, double inner, double separation)
      {
        _ids = _ready ? cells_in(_sim.tissue(), {outer, inner, separation}) : std::vector<int>();
        return view(_ids);
      }

      //! Hold the outline of an open tissue where it is, or let it go.
      void hold_outline(bool held) { _sim.hold_outline(held); }

      //! Options: feedback, tau, shells, power. What is left out stays as it is. How much there can be is set by type.
      std::string set_myosin(val options)
      {
        return guarded([&]
        {
          Myosin& m = _sim.myosin();
          const double tau = number(options, "tau", m.tau), shells = number(options, "shells", m.shells), power = number(options, "power", m.power);
          if (!(tau >= 0.0) || !(shells >= 0.0) || !(shells <= 20.0) || !(power >= 2.0) || std::fmod(power, 2.0) != 0.0)
            throw std::invalid_argument("These numbers make no sense for myosin.");
          m.tau = tau;
          m.shells = static_cast<int>(shells);
          m.power = static_cast<int>(power);
          const val feedback = options["feedback"];
          if (!feedback.isUndefined())
            m.feedback = feedback.as<bool>();
        });
      }

      std::string set_most_myosin(int type, double m0)
      {
        return guarded([&]
        {
          if (!(m0 >= 0.0))
            throw std::invalid_argument("There cannot be less than no myosin.");
          _sim.myosin().m0.set(type, m0);
        });
      }

      //! Give all junctions new myosin: "x" for more on sides along x, "even" for the same everywhere.
      std::string start_myosin(const std::string& how)
      {
        return guarded([&]
        {
          _sim.start_myosin(pick(how, "x", Myosin::Start::AlongX, "even", Myosin::Start::Even));
          update();
        });
      }

      //! Time over which the flow and the rates of deformation are averaged.
      void set_memory(double time) { _sim.flow().memory = _sim.graner().memory = std::max(1e-3, time); }

      //! Measure the flow and the deformation of the tissue from now on.
      void start_measuring()
      {
        if (!_ready)
          return;
        _sim.flow().start(_sim.tissue());
        _sim.graner().start(_sim.tissue(), _sim.cell_size()*_sim.cell_size());
      }

      std::string set_force(const std::string& force, const std::string& name, int type, double value)
      {
        return guarded([&] { _sim.forces().get(force).set(name, type, value); });
      }

      void set_dynamics(double dt, double friction, double temperature)
      {
        _sim.integrator().dt = dt;
        _sim.integrator().friction = friction;
        _sim.integrator().temperature = temperature;
      }

      //! Friction between and inside cells, see wet_friction.hpp. The friction of setDynamics is then that with the surface.
      /*! Options: enabled, contact, side, shape, inMyosin (does myosin feel the viscous stress?), tolerance; type for the
       *  cells that contact, side and shape are meant for. What is left out stays as it is. */
      std::string set_wet(val options)
      {
        return guarded([&]
        {
          WetFriction& w = _sim.wet();
          const int type = static_cast<int>(number(options, "type", 0));
          for (const char* name : {"contact", "side", "shape"})
            if (!options[name].isUndefined())
              w.set(name, type, options[name].as<double>());
          const double tolerance = number(options, "tolerance", w.tolerance);
          if (!(tolerance > 0.0))
            throw std::invalid_argument("The tolerance must be positive.");
          w.tolerance = tolerance;
          if (!options["enabled"].isUndefined())
            w.enabled = options["enabled"].as<bool>();
          if (!options["inMyosin"].isUndefined())
            _sim.myosin().viscous = options["inMyosin"].as<bool>();
        });
      }

      //! Options: mode ("none", "oscillating", "steady" or "quasistatic"), amplitude and period, rate, step; see shear.hpp.
      /*! What is left out stays as it is. In quasi-static shear run() counts iterations, and the time is the strain. */
      std::string set_shear(val options)
      {
        return guarded([&]
        {
          Shear::Settings s = _sim.shear().settings();
          s.amplitude = number(options, "amplitude", s.amplitude);
          s.period = number(options, "period", s.period);
          s.rate = number(options, "rate", s.rate);
          s.step = number(options, "step", s.step);
          if (!options["mode"].isUndefined())
          {
            const std::string mode = options["mode"].as<std::string>();
            if (mode == "none")
              s.mode = Shear::Mode::Off;
            else if (mode == "oscillating")
              s.mode = Shear::Mode::Oscillating;
            else
              s.mode = pick(mode, "steady", Shear::Mode::Steady, "quasistatic", Shear::Mode::Quasistatic);
          }
          _sim.set_shear(s);
        });
      }

      //! Call if the tissue has other properties from now on, so that no cycle mixes the two.
      void measure_shear_again() { _sim.measure_shear_again(); }

      //! Oscillating shear: strain and stress in turn, over the last full cycle (or the present one so far).
      val shear_loop(bool last) const { return view(last ? _sim.shear().last_loop() : _sim.shear().loop()); }

      //! Bring the tissue to rest at once, without letting time pass. False if it is not quite there after so many iterations.
      bool relax(int most)
      {
        if (!_ready)
          return true;
        const bool done = _sim.relax(most);
        update();
        return done;
      }

      //! Lengths in units of the mean cell size.
      std::string set_flips(bool enabled, double min_length, double new_length)
      {
        return guarded([&]
        {
          _sim.set_t1_lengths(min_length, new_length);
          _sim.topology().t1_enabled = enabled;
        });
      }

      //! Off only for comparisons with AJM, which has no constraints.
      void set_constraints(bool enabled) { _sim.constraints().enabled = enabled; }

      void set_extrusion(bool enabled) { _sim.topology().extrude_cells = enabled; }

      //! Make n steps. Returns the number made; if it is smaller, message() says why.
      int run(int n)
      {
        if (!_ready)
          return 0;
        const int done = _sim.run(n);
        update();
        return done;
      }

      std::string message() const { return _sim.message(); }

      //! Recompute forces, tensions and stresses, for example after a parameter has changed while paused.
      void update()
      {
        if (!_ready)
          return;
        _sim.refresh();
        if (_sim.topology().version() != _version)
        {
          _snapshot.update_connectivity(_sim);
          _version = _sim.topology().version();
        }
        _snapshot.update_positions(_sim);
      }

      std::string ablate_junction(int id) { return cut([&] { return _sim.ablate_junction(id); }); }
      std::string ablate_cells(val ids) { return cut([&] { return _sim.ablate_cells(list(ids)); }); }
      std::string remove_cells(val ids) { return cut([&] { return _sim.remove_cells(list(ids)); }); }
      std::string fuse_cells(val ids) { return cut([&] { return _sim.fuse_cells(list(ids)); }); }
      std::string fuse_across(int junction) { return cut([&] { return _sim.fuse_across(junction); }); }
      std::string divide_cells(val ids, bool grow) { return cut([&] { return _sim.divide_cells(list(ids), grow); }); }
      //! Along the line through (x, y) in the direction (dx, dy).
      std::string divide_cell_along(int id, double x, double y, double dx, double dy, bool grow)
      {
        return cut([&] { return _sim.divide_cell(id, Vec(x, y), Vec(dx, dy), grow); });
      }
      std::string resize_cells(val ids, double factor) { return cut([&] { return _sim.resize_cells(list(ids), factor); }); }
      std::string add_cell(int junction) { return cut([&] { return _sim.add_cell(junction); }); }

      //! How fast cells grow, shrink or leave: change of size per unit time.
      void set_growth_rate(double rate) { _sim.growth().rate = std::max(1e-4, rate); }

      //! Push a junction through a T1 while the simulation runs. The speed is in cell sizes per unit time.
      std::string drive_junction(int id, double speed)
      {
        if (!_ready)
          return "There is no tissue yet.";
        return _sim.drive_junction(id, speed) ? "" : _sim.message();
      }

      void release_junction() { _sim.driver().release(); }

      //! State of the driven junction. The length counts as negative before the flip.
      val driven_junction()
      {
        static const char* const names[] = {"idle", "shrinking", "growing", "done", "failed"};
        const JunctionDriver& d = _sim.driver();
        val o = val::object(), cells = val::array();
        for (int i = 0; i < 4; i++)
          cells.set(i, d.cell(i));
        o.set("phase", std::string(names[static_cast<int>(d.phase())]));
        o.set("junction", d.edge());
        o.set("length", d.progress(_sim.tissue()));
        o.set("cells", cells);
        return o;
      }

      //! Everything about one cell or wound; undefined if it no longer exists.
      val cell_info(int id)
      {
        FH fh = _sim.tissue().face(id);
        if (!_ready || !fh.valid() || fh->erased || fh->is_outside())
          return val::undefined();
        const auto& d = fh->data();
        val o = val::object();
        o.set("id", id);
        o.set("kind", std::string(fh->is_wound() ? "wound" : "cell"));
        o.set("area", d.area);
        o.set("perimeter", d.perim);
        o.set("sides", fh->nsides);
        if (fh->is_cell())
        {
          o.set("size", d.size);          // preferred area in units of A0
          o.set("goal", d.goal);          // what the size is changing to
          o.set("leaving", d.leaving);
          o.set("A0", d.A0);
          o.set("P0", d.P0);
          o.set("pressure", -0.5*d.stress.trace());
          o.set("shear", std::hypot(0.5*(d.stress.xx - d.stress.yy), d.stress.xy));
          o.set("energy", _sim.forces().energy(fh));
          o.set("type", d.type);
          double myosin = 0.0;
          for (HE he : _sim.tissue().around(fh))
            myosin += he->data().len*std::max(0.0, he->data().myo);
          o.set("myosin", d.perim > 0.0 ? myosin/d.perim : 0.0);         // mean over its sides, by length
        }
        return o;
      }

      val junction_info(int id)
      {
        EH eh = _sim.tissue().edge(id);
        if (!_ready || !eh.valid() || eh->erased)
          return val::undefined();
        val o = val::object();
        o.set("id", id);
        o.set("length", eh->he()->data().len);
        o.set("tension", eh->data().tension);
        o.set("refusal", explain(_sim.tissue().can_T1(eh)));      // why it cannot flip; empty if it can
        return o;
      }

      //! Changes whenever the arrays returned by connectivity() change.
      std::uint32_t connectivity_version() const { return _version; }

      val connectivity() const
      {
        val o = val::object();
        o.set("cellId", view(_snapshot.cell_id));
        o.set("cellKind", view(_snapshot.cell_kind));
        o.set("cellLeaving", view(_snapshot.cell_leaving));
        o.set("cellType", view(_snapshot.cell_type));
        o.set("cellStart", view(_snapshot.cell_start));
        o.set("cellVertices", view(_snapshot.cell_vertices));
        o.set("junctionId", view(_snapshot.junction_id));
        o.set("junctionVertices", view(_snapshot.junction_vertices));
        o.set("junctionCells", view(_snapshot.junction_cells));
        return o;
      }

      val positions() const { return view(_snapshot.positions); }
      val centres() const { return view(_snapshot.centres); }
      //! The points that move if the centres of the cells do; empty otherwise. In general they are not the centroids, which centres() gives.
      val seeds() const { return view(_snapshot.seeds); }

      //! An unknown name gives an empty array.
      val cell_values(const std::string& name)
      {
        if (!guarded([&] { _snapshot.cell_values(_sim, name, _cell_values); }).empty())
          _cell_values.clear();
        return view(_cell_values);
      }

      //! x and y per cell. An unknown name gives an empty array.
      val cell_vectors(const std::string& name)
      {
        if (!guarded([&] { _snapshot.cell_vectors(_sim, name, _cell_vectors); }).empty())
          _cell_vectors.clear();
        return view(_cell_vectors);
      }

      //! The p-atic order of the shape of each cell, averaged over a circle if the radius is not zero; see Snapshot::order.
      val shape_order(double radius)
      {
        _order.clear();
        if (_ready)
          _snapshot.order(_sim, radius, _order);
        return view(_order);
      }

      //! How the order gets weaker with the radius of the circles, see OrderField::decay: the radius and |Q_p| for p = 2 to 6, one after the other.
      val order_decay()
      {
        _decay.clear();
        if (_ready)
          for (const auto& mean : OrderField(_sim.tissue()).decay())
          {
            _decay.push_back(mean.radius);
            _decay.insert(_decay.end(), mean.strength.begin(), mean.strength.end());
          }
        return view(_decay);
      }

      val junction_values(const std::string& name)
      {
        if (!guarded([&] { _snapshot.junction_values(_sim, name, _junction_values); }).empty())
          _junction_values.clear();
        return view(_junction_values);
      }

      //! Tensors as x, y, xx, xy, yy, one after the other; see Snapshot::tensors. An unknown name gives an empty array.
      val tensors(const std::string& name, double size)
      {
        if (!_ready || !guarded([&] { Snapshot::tensors(_sim, name, size, _tensors); }).empty())
          _tensors.clear();
        return view(_tensors);
      }

      //! Everything another program needs to go on from here, see Snapshot::State.
      val state()
      {
        if (_ready)
          Snapshot::state(_sim, _state);
        val o = val::object();
        o.set("r", view(_state.r));
        o.set("fixed", view(_state.fixed));
        o.set("kind", view(_state.kind));
        o.set("type", view(_state.type));
        o.set("start", view(_state.start));
        o.set("vertices", view(_state.vertices));
        o.set("A0", view(_state.A0));
        o.set("P0", view(_state.P0));
        o.set("direction", view(_state.direction));
        o.set("myosin", view(_state.myosin));
        o.set("seed", view(_state.seed));
        return o;
      }

      //! The averaged velocity on a grid: nx, ny, x0, y0, dx, dy and v, with x and y for each node, row by row. NaN outside the tissue.
      val flow_grid(double spacing, double width)
      {
        val o = val::object();
        if (!_ready || !guarded([&] { Snapshot::flow_grid(_sim, spacing, width, _grid); }).empty())
          _grid = Snapshot::FlowGrid();
        o.set("nx", _grid.nx);
        o.set("ny", _grid.ny);
        o.set("x0", _grid.x0);
        o.set("y0", _grid.y0);
        o.set("dx", _grid.dx);
        o.set("dy", _grid.dy);
        o.set("v", view(_grid.v));
        return o;
      }

      //! How the tissue has changed its shape since the start of the measurement; see graner.hpp.
      /*! For all cells or only for the active ones: total, rearranged and cells, each as [xx, xy, yy]. */
      val deformation(bool active_only)
      {
        const Graner::History& h = active_only ? _sim.graner().active() : _sim.graner().all();
        auto tensor = [](const SymTensor& t)
        {
          val a = val::array();
          a.set(0, t.xx);
          a.set(1, t.xy);
          a.set(2, t.yy);
          return a;
        };
        val o = val::object();
        o.set("total", tensor(h.total));
        o.set("rearranged", tensor(h.rearranged));
        o.set("cells", tensor(h.strain));
        return o;
      }

      val status()
      {
        val o = val::object();
        const Box& box = _sim.tissue().box();
        const auto& e = _sim.topology().events();
        o.set("time", _sim.time());
        o.set("steps", static_cast<double>(_sim.steps()));
        o.set("cells", _sim.num_cells());
        o.set("wounds", _sim.num_wounds());
        o.set("folded", _sim.num_folded());
        o.set("meanArea", _sim.mean_area());
        o.set("cellSize", _sim.cell_size());
        o.set("energy", _sim.forces().energy());
        o.set("periodic", box.periodic());
        o.set("lx", box.lx());
        o.set("ly", box.ly());
        o.set("strain", box.strain());
        o.set("tilt", box.tilt());                  // shift of the copy above the box
        o.set("shearRate", _sim.flow().shear_rate());                  // averaged like the flow, which is relative to the shear
        const auto now = _sim.sheared();
        val sheared = val::object();
        const Shear& shear = _sim.shear();
        sheared.set("ready", !shear.quasistatic() || now.rate > 0.0);  // false until the first state at rest
        sheared.set("strain", now.strain);
        sheared.set("stress", now.stress.xy);
        sheared.set("energy", now.energy);
        sheared.set("iterations", now.iterations);
        sheared.set("givenUp", static_cast<double>(now.given_up));
        const auto& cycle = shear.cycle();
        sheared.set("middle", shear.middle());
        sheared.set("phase", shear.phase());
        sheared.set("period", shear.settings().period);
        sheared.set("cycle", cycle.number);                            // full cycles measured with these settings
        sheared.set("storage", cycle.storage);
        sheared.set("loss", cycle.loss);
        sheared.set("change", cycle.change);
        o.set("sheared", sheared);
        o.set("flips", e.t1);
        o.set("lastingFlips", _sim.topology().lasting_flips());
        o.set("cellsAblated", e.cells_ablated);
        o.set("cellsFused", e.cells_fused);
        o.set("cellsRemoved", e.cells_removed);
        o.set("cellsDivided", e.cells_divided);
        o.set("cellsAdded", e.cells_added);
        o.set("woundsMade", e.wounds_made);
        o.set("woundsClosed", e.wounds_closed);
        return o;
      }

      //! Empty if the mesh is sound. For tests.
      std::string check_mesh() { return _sim.tissue().check(); }

    private:

      template<typename T>
      static T pick(const std::string& value, const char* a, T for_a, const char* b, T for_b)
      {
        if (value == a)
          return for_a;
        if (value == b)
          return for_b;
        throw std::invalid_argument("Unknown option: " + value);
      }

      static std::vector<int> list(const val& ids) { return emscripten::convertJSArrayToNumberVector<int>(ids); }

      std::string cut(const std::function<bool()>& body)
      {
        if (!_ready)
          return "There is no tissue yet.";
        if (!body())
          return _sim.message();
        update();
        return "";
      }

      Simulation _sim;
      Snapshot _snapshot;
      std::vector<float> _cell_values, _cell_vectors, _junction_values, _tensors, _order;
      std::vector<double> _decay;
      std::vector<int> _ids;
      Snapshot::FlowGrid _grid;
      Snapshot::State _state;
      std::uint32_t _version = 0;
      bool _ready = false;
  };
}

EMSCRIPTEN_BINDINGS(webvm)
{
  emscripten::class_<Engine>("Engine")
    .constructor<>()
    .function("create", &Engine::create)
    .function("setModel", &Engine::set_model)
    .function("setTarget", &Engine::set_target)
    .function("setTypes", &Engine::set_types)
    .function("crescent", &Engine::crescent)
    .function("holdOutline", &Engine::hold_outline)
    .function("setMyosin", &Engine::set_myosin)
    .function("setMostMyosin", &Engine::set_most_myosin)
    .function("startMyosin", &Engine::start_myosin)
    .function("setMemory", &Engine::set_memory)
    .function("startMeasuring", &Engine::start_measuring)
    .function("setForce", &Engine::set_force)
    .function("setDynamics", &Engine::set_dynamics)
    .function("setWet", &Engine::set_wet)
    .function("setShear", &Engine::set_shear)
    .function("measureShearAgain", &Engine::measure_shear_again)
    .function("shearLoop", &Engine::shear_loop)
    .function("relax", &Engine::relax)
    .function("setFlips", &Engine::set_flips)
    .function("setConstraints", &Engine::set_constraints)
    .function("setExtrusion", &Engine::set_extrusion)
    .function("run", &Engine::run)
    .function("message", &Engine::message)
    .function("update", &Engine::update)
    .function("ablateJunction", &Engine::ablate_junction)
    .function("ablateCells", &Engine::ablate_cells)
    .function("removeCells", &Engine::remove_cells)
    .function("fuseCells", &Engine::fuse_cells)
    .function("fuseAcross", &Engine::fuse_across)
    .function("divideCells", &Engine::divide_cells)
    .function("divideCellAlong", &Engine::divide_cell_along)
    .function("resizeCells", &Engine::resize_cells)
    .function("addCell", &Engine::add_cell)
    .function("setGrowthRate", &Engine::set_growth_rate)
    .function("driveJunction", &Engine::drive_junction)
    .function("releaseJunction", &Engine::release_junction)
    .function("drivenJunction", &Engine::driven_junction)
    .function("cellInfo", &Engine::cell_info)
    .function("junctionInfo", &Engine::junction_info)
    .function("connectivityVersion", &Engine::connectivity_version)
    .function("connectivity", &Engine::connectivity)
    .function("positions", &Engine::positions)
    .function("centres", &Engine::centres)
    .function("seeds", &Engine::seeds)
    .function("cellValues", &Engine::cell_values)
    .function("cellVectors", &Engine::cell_vectors)
    .function("shapeOrder", &Engine::shape_order)
    .function("orderDecay", &Engine::order_decay)
    .function("junctionValues", &Engine::junction_values)
    .function("tensors", &Engine::tensors)
    .function("state", &Engine::state)
    .function("flowGrid", &Engine::flow_grid)
    .function("deformation", &Engine::deformation)
    .function("status", &Engine::status)
    .function("checkMesh", &Engine::check_mesh);
}
