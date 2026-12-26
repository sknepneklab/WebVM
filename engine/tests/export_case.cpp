// Writes a tissue and everything WebVM computes for it as JSON. Read by tools/compare_with_ajm.py and test_module.mjs.
//
// usage: export_case <kind> <cells> <seed> <flips 0|1> <steps> <rules ajm|webvm> <output file>
//
// Kinds: periodic, open, honeycomb; and streak, streak-shape, streak-both, which are open discs held at the outline with a crescent
// of active cells, whose active stress follows the myosin, the shape of the cells, or both. With "wet-" in front, there is wet
// friction and none with a surface. Friction differs between the two types of cells, and myosin feels the viscous stress.
//
// With the rules of AJM there are no constraints, and cells push themselves only in the honeycomb, which is periodic.
// With the rules of WebVM all cells push themselves, and their directions turn.

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "simulation.hpp"

using namespace webvm;

namespace
{
  FILE* out;

  void vertices(Tissue& t, const char* name, bool force)
  {
    std::fprintf(out, "\"%s\": [", name);
    const char* sep = "";
    for (VH vh : t.vertices())
    {
      const Vec v = force ? vh->data().force : vh->r;
      std::fprintf(out, "%s[%.17g, %.17g]", sep, v.x, v.y);
      sep = ", ";
    }
    std::fprintf(out, "]");
  }

  void faces(Tissue& t, const char* name)
  {
    std::fprintf(out, "\"%s\": [", name);
    const char* sep = "";
    for (FH fh : t.faces())
    {
      const auto& d = fh->data();
      std::fprintf(out, "%s{\"outer\": %s, \"area\": %.17g, \"perim\": %.17g, \"n\": [%.17g, %.17g], \"stress\": [%.17g, %.17g, %.17g], \"viscous\": [%.17g, %.17g, %.17g], \"vertices\": [", sep,
                   fh->is_outside() ? "true" : "false", d.area, d.perim, d.n.x, d.n.y, d.stress.xx, d.stress.xy, d.stress.yy, d.viscous.xx, d.viscous.xy, d.viscous.yy);
      sep = "";
      for (HE he : t.around(fh))
      {
        std::fprintf(out, "%s%d", sep, he->from().idx());
        sep = ", ";
      }
      std::fprintf(out, "], \"myosin\": [");
      sep = "";
      for (HE he : t.around(fh))
      {
        std::fprintf(out, "%s%.17g", sep, he->data().myo);
        sep = ", ";
      }
      std::fprintf(out, "], \"type\": %d, \"Q\": [%.17g, %.17g, %.17g], \"outline\": [", d.type, d.Q.xx, d.Q.xy, d.Q.yy);
      sep = "";
      for (HE he : t.around(fh))
      {
        std::fprintf(out, "%s%s", sep, t.on_outline(he->from()) ? "true" : "false");
        sep = ", ";
      }
      std::fprintf(out, "]}");
      sep = ", ";
    }
    std::fprintf(out, "]");
  }
}

namespace
{
  //! The link statistics over the whole run.
  void link_statistics(Simulation& sim)
  {
    std::fprintf(out, "\"links\": {\"time\": %.17g, \"cell_area\": %.17g, \"cells\": [", sim.time(), sim.graner().cell_area());
    const char* sep = "";
    for (FH fh : sim.tissue().faces())
    {
      const LinkSums* s = fh->is_cell() ? sim.graner().sums(fh) : nullptr;
      if (!s)
        continue;
      const SymTensor M = (1.0/s->n_after)*s->after, T = (1.0/s->links())*s->changed, V = s->total_rate(), P = s->rearrangement_rate(),
                      U = s->strain(sim.graner().cell_area());
      std::fprintf(out, "%s{\"id\": %d", sep, fh.idx());
      for (const auto& entry : {std::make_pair("M", M), std::make_pair("T", T), std::make_pair("V", V), std::make_pair("P", P), std::make_pair("U", U)})
        std::fprintf(out, ", \"%s\": [%.17g, %.17g, %.17g]", entry.first, entry.second.xx, entry.second.xy, entry.second.yy);
      std::fprintf(out, ", \"rotation\": %.17g}", s->rotation_rate());
      sep = ", ";
    }
    std::fprintf(out, "]}, ");
  }
}

int main(int argc, char** argv)
{
  if (argc != 8 || !(out = std::fopen(argv[7], "w")))
    return 1;
  const double k_area = 1.0, k_perimeter = 0.35, A0 = 1.1, p0 = 3.75, dt = 0.01, min_length = 0.03, new_length = 0.045;
  Simulation sim;
  TissueSpec spec;
  spec.cells = std::atoi(argv[2]);
  spec.relax = 2;
  const unsigned seed = std::atoi(argv[3]);
  const bool wet = std::strncmp(argv[1], "wet-", 4) == 0;
  const char* kind = argv[1] + (wet ? 4 : 0);
  const bool honeycomb = std::strcmp(kind, "honeycomb") == 0;
  if (honeycomb)
    spec.lattice = Lattice::Hexagonal;
  const bool sheared = std::strcmp(kind, "shear") == 0;
  const bool ajm = std::strcmp(argv[6], "ajm") == 0;
  const bool streak = std::strncmp(kind, "streak", 6) == 0;
  const double push = honeycomb ? 0.6 : ajm || streak || wet ? 0.0 : 0.3, Dr = ajm ? 0.0 : 0.5;
  if (honeycomb || sheared || std::strcmp(kind, "periodic") == 0)
    sim.create_periodic(spec, seed);
  else
    sim.create_open(spec, seed);
  sim.set_target(0, A0, p0);
  sim.set_t1_lengths(min_length, new_length);
  sim.forces().get("area").set("k", 0, k_area);
  sim.forces().get("perimeter").set("k", 0, k_perimeter);
  sim.forces().get("propulsion").set("f", 0, push);
  sim.forces().get("propulsion").set("Dr", 0, Dr);
  sim.integrator().dt = dt;
  sim.constraints().enabled = !ajm;
  sim.topology().t1_enabled = std::atoi(argv[4]) != 0;
  const double zeta = streak ? -0.8 : 0.0, m0 = 0.9, tau = 2.0;
  if (streak)
  {
    sim.hold_outline(true);
    sim.set_type(cells_in(sim.tissue(), Crescent()), 1);
    Force& active = sim.forces().get("nematic");
    active.set("zeta", 1, zeta);
    active.set("length", 0, std::strcmp(kind, "streak") != 0);
    active.set("myosin", 0, std::strcmp(kind, "streak-shape") != 0);
    sim.myosin().m0.set(1, m0);
    sim.myosin().tau = tau;
    sim.start_myosin(Myosin::Start::AlongX);
  }
  const double contact[2] = {1.0, 1.7}, side[2] = {0.3, 0.0}, shape[2] = {1.2, 0.8};         // passive and active cells
  if (wet)
  {
    sim.wet().enabled = true;
    sim.wet().tolerance = 1e-13;
    sim.integrator().friction = 0.0;
    sim.myosin().viscous = true;
    for (int type = 0; type < 2; type++)
    {
      sim.wet().set("contact", type, contact[type]);
      sim.wet().set("side", type, side[type]);
      sim.wet().set("shape", type, shape[type]);
    }
  }
  const int steps = std::atoi(argv[5]);
  sim.graner().interval = steps*dt;
  sim.graner().memory = 0.0;
  sim.refresh();

  Tissue& t = sim.tissue();
  std::fprintf(out, "{\"cells\": %d, \"seed\": %u, ", spec.cells, seed);
  std::fprintf(out, "\"k_area\": %.17g, \"k_perimeter\": %.17g, \"A0\": %.17g, \"p0\": %.17g, \"dt\": %.17g, ", k_area, k_perimeter, A0, p0, dt);
  std::fprintf(out, "\"min_length\": %.17g, \"new_length\": %.17g, ", sim.topology().min_length, sim.topology().new_length);
  std::fprintf(out, "\"push\": %.17g, \"Dr\": %.17g, ", push, Dr);
  std::fprintf(out, "\"zeta\": %.17g, \"m0\": %.17g, \"tau\": %.17g, \"shells\": %d, \"held\": %s, ", zeta, m0, tau, sim.myosin().shells, streak ? "true" : "false");
  std::fprintf(out, "\"box\": [%.17g, %.17g], ", t.box().lx(), t.box().ly());
  if (wet)
    std::fprintf(out, "\"wet\": {\"contact\": [%.17g, %.17g], \"side\": [%.17g, %.17g], \"shape\": [%.17g, %.17g]}, ",
                 contact[0], contact[1], side[0], side[1], shape[0], shape[1]);
  vertices(t, "r", false);
  std::fprintf(out, ", ");
  vertices(t, "force", true);
  std::fprintf(out, ", ");
  faces(t, "faces");
  const double rate = 0.3;
  int done = 0;
  if (sheared && wet)
  {
    // AJM knows the friction due to shear only in a box that is still a rectangle, so this is one step without the deformation.
    sim.forces().compute();
    if (steps == 1 && sim.integrator().step(t, sim.wet(), sim.topology().version(), sim.driver(), sim.growth(), sim.constraints(), sim.rng(), 1.0, dt, rate).empty())
      done = 1;
    t.update_geometry();
    sim.forces().compute_stress();
    sim.wet().add_stress(t, rate);
  }
  else
  {
    if (sheared)
    {
      Shear::Settings shear;
      shear.mode = Shear::Mode::Steady;
      shear.rate = rate;
      sim.set_shear(shear);
    }
    done = sim.run(steps);
    sim.refresh();
  }
  if (sheared)
    std::fprintf(out, ", \"rate\": %.17g, \"strain\": %.17g", rate, t.box().strain());
  std::fprintf(out, ", \"steps\": %d, \"t1\": %d, ", done, sim.topology().events().t1);
  link_statistics(sim);
  vertices(t, "r_end", false);
  std::fprintf(out, ", ");
  faces(t, "faces_end");
  std::fprintf(out, "}\n");
  std::fclose(out);
  if (done < steps)
    std::fprintf(stderr, "%s\n", sim.message().c_str());
  return done == steps ? 0 : 2;
}
