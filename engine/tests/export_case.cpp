// Writes a tissue and everything WebVM computes for it as JSON. Read by tools/compare_with_ajm.py and test_module.mjs.
//
// usage: export_case <periodic|open|honeycomb> <cells> <seed> <flips 0|1> <steps> <rules ajm|webvm> <output file>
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
      std::fprintf(out, "%s{\"outer\": %s, \"area\": %.17g, \"perim\": %.17g, \"n\": [%.17g, %.17g], \"stress\": [%.17g, %.17g, %.17g], \"vertices\": [", sep,
                   fh->is_outside() ? "true" : "false", d.area, d.perim, d.n.x, d.n.y, d.stress.xx, d.stress.xy, d.stress.yy);
      sep = "";
      for (HE he : t.around(fh))
      {
        std::fprintf(out, "%s%d", sep, he->from().idx());
        sep = ", ";
      }
      std::fprintf(out, "], \"outline\": [");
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
  const bool honeycomb = std::strcmp(argv[1], "honeycomb") == 0;
  if (honeycomb)
    spec.lattice = Lattice::Hexagonal;
  const bool ajm = std::strcmp(argv[6], "ajm") == 0;
  const double push = honeycomb ? 0.6 : ajm ? 0.0 : 0.3, Dr = ajm ? 0.0 : 0.5;
  if (honeycomb || std::strcmp(argv[1], "periodic") == 0)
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
  sim.refresh();

  Tissue& t = sim.tissue();
  std::fprintf(out, "{\"cells\": %d, \"seed\": %u, ", spec.cells, seed);
  std::fprintf(out, "\"k_area\": %.17g, \"k_perimeter\": %.17g, \"A0\": %.17g, \"p0\": %.17g, \"dt\": %.17g, ", k_area, k_perimeter, A0, p0, dt);
  std::fprintf(out, "\"min_length\": %.17g, \"new_length\": %.17g, ", sim.topology().min_length, sim.topology().new_length);
  std::fprintf(out, "\"push\": %.17g, \"Dr\": %.17g, ", push, Dr);
  std::fprintf(out, "\"box\": [%.17g, %.17g], ", t.box().a().x, t.box().b().y);
  vertices(t, "r", false);
  std::fprintf(out, ", ");
  vertices(t, "force", true);
  std::fprintf(out, ", ");
  faces(t, "faces");
  const int steps = std::atoi(argv[5]);
  const int done = sim.run(steps);
  sim.refresh();
  std::fprintf(out, ", \"steps\": %d, \"t1\": %d, ", done, sim.topology().events().t1);
  vertices(t, "r_end", false);
  std::fprintf(out, ", ");
  faces(t, "faces_end");
  std::fprintf(out, "}\n");
  std::fclose(out);
  return done == steps ? 0 : 2;
}
