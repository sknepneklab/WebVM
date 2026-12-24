// The engine as a JavaScript class. See docs/engine.md for how to use it.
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
        o.set("steps", static_cast<double>(_sim.steps()));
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
      std::vector<float> _cell_values, _cell_vectors, _junction_values;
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
    .function("cellValues", &Engine::cell_values)
    .function("cellVectors", &Engine::cell_vectors)
    .function("junctionValues", &Engine::junction_values)
    .function("status", &Engine::status)
    .function("checkMesh", &Engine::check_mesh);
}
