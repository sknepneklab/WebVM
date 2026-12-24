// The engine as a JavaScript class. See docs/engine.md for how to use it.
//
// Arrays are returned as views of the engine's memory. A view is valid until
// the next call to the engine, so copy it if you need it for longer.
//
// Functions that can be refused return "" on success and otherwise the reason,
// in words that can be shown to the user.

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <functional>
#include <string>
#include <vector>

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

      std::string set_target(int type, double A0, double p0)
      {
        return guarded([&] { _sim.set_target(type, A0, p0); });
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

      //! Lengths in units of the mean cell size.
      std::string set_flips(bool enabled, double min_length, double new_length)
      {
        return guarded([&]
        {
          _sim.set_t1_lengths(min_length, new_length);
          _sim.topology().t1_enabled = enabled;
        });
      }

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
      std::string ablate_cells(val ids)
      {
        const auto cells = emscripten::convertJSArrayToNumberVector<int>(ids);
        return cut([&] { return _sim.ablate_cells(cells); });
      }
      std::string fuse_cells(int junction) { return cut([&] { return _sim.fuse_cells(junction); }); }

      //! Changes whenever the arrays returned by connectivity() change.
      std::uint32_t connectivity_version() const { return _version; }

      val connectivity() const
      {
        val o = val::object();
        o.set("cellId", view(_snapshot.cell_id));
        o.set("cellKind", view(_snapshot.cell_kind));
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

      //! An unknown name gives an empty array.
      val cell_values(const std::string& name)
      {
        if (!guarded([&] { _snapshot.cell_values(_sim, name, _cell_values); }).empty())
          _cell_values.clear();
        return view(_cell_values);
      }

      val junction_values(const std::string& name)
      {
        if (!guarded([&] { _snapshot.junction_values(_sim, name, _junction_values); }).empty())
          _junction_values.clear();
        return view(_junction_values);
      }

      val status()
      {
        val o = val::object();
        const Box& box = _sim.tissue().box();
        const auto& e = _sim.topology().events();
        o.set("time", _sim.time());
        o.set("cells", _sim.num_cells());
        o.set("wounds", _sim.num_wounds());
        o.set("folded", _sim.num_folded());
        o.set("meanArea", _sim.mean_area());
        o.set("cellSize", _sim.cell_size());
        o.set("energy", _sim.forces().energy());
        o.set("periodic", box.periodic());
        o.set("lx", box.a().x);
        o.set("ly", box.b().y);
        o.set("flips", e.t1);
        o.set("lastingFlips", _sim.topology().lasting_flips());
        o.set("cellsAblated", e.cells_ablated);
        o.set("cellsFused", e.cells_fused);
        o.set("cellsExtruded", e.cells_extruded);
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
      std::vector<float> _cell_values, _junction_values;
      std::uint32_t _version = 0;
      bool _ready = false;
  };
}

EMSCRIPTEN_BINDINGS(webvm)
{
  emscripten::class_<Engine>("Engine")
    .constructor<>()
    .function("create", &Engine::create)
    .function("setTarget", &Engine::set_target)
    .function("setForce", &Engine::set_force)
    .function("setDynamics", &Engine::set_dynamics)
    .function("setFlips", &Engine::set_flips)
    .function("setExtrusion", &Engine::set_extrusion)
    .function("run", &Engine::run)
    .function("message", &Engine::message)
    .function("update", &Engine::update)
    .function("ablateJunction", &Engine::ablate_junction)
    .function("ablateCells", &Engine::ablate_cells)
    .function("fuseCells", &Engine::fuse_cells)
    .function("connectivityVersion", &Engine::connectivity_version)
    .function("connectivity", &Engine::connectivity)
    .function("positions", &Engine::positions)
    .function("centres", &Engine::centres)
    .function("cellValues", &Engine::cell_values)
    .function("junctionValues", &Engine::junction_values)
    .function("status", &Engine::status)
    .function("checkMesh", &Engine::check_mesh);
}
