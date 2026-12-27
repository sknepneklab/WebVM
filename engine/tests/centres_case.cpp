// Writes a tissue of the active vertex model and what WebVM computes for it as JSON. Read by tools/compare_with_samos.py.
//
// usage: centres_case <kind> <cells> <seed> <p0> <steps> <output file>
//
// Kinds: plain; soft, with a repulsion between the centres; average, with directions that turn at random, which adds means over the
// second half of the run. In the first two the directions stay the same, so that two codes can be compared step by step.

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "simulation.hpp"

using namespace webvm;

namespace
{
  FILE* out;

  void cells(Simulation& sim, const char* name)
  {
    std::fprintf(out, "\"%s\": [", name);
    const char* sep = "";
    for (FH fh : sim.tissue().faces())
    {
      const auto& d = fh->data();
      std::fprintf(out, "%s{\"r\": [%.17g, %.17g], \"n\": [%.17g, %.17g], \"force\": [%.17g, %.17g], \"area\": %.17g, \"perimeter\": %.17g, \"stress\": [%.17g, %.17g, %.17g]}",
                   sep, d.centre.x, d.centre.y, d.n.x, d.n.y, d.force.x, d.force.y, d.area, d.perim, d.stress.xx, d.stress.xy, d.stress.yy);
      sep = ",\n";
    }
    std::fprintf(out, "]");
  }
}

int main(int argc, char** argv)
{
  if (argc != 7 || !(out = std::fopen(argv[6], "w")))
    return 1;
  const bool average = std::strcmp(argv[1], "average") == 0, soft = std::strcmp(argv[1], "soft") == 0;
  // The units of the reference runs of SAMoS: K = Gamma = 1 in an energy with factors 1/2, and A0 = pi
  const double k = 0.5, A0 = M_PI, p0 = std::atof(argv[4]), push = 0.1, Dr = average ? 0.1 : 0.0, dt = 0.01;
  const double strength = soft ? 2.0 : 0.0, range = 0.8*std::sqrt(A0);
  const int steps = std::atoi(argv[5]);
  Simulation sim;
  TissueSpec spec;
  spec.cells = std::atoi(argv[2]);
  spec.cell_area = A0;
  spec.relax = 1;
  sim.create_periodic(spec, std::atoi(argv[3]));
  sim.set_target(0, A0, p0);
  sim.forces().get("area").set("k", 0, k);
  sim.forces().get("perimeter").set("k", 0, k);
  sim.forces().get("propulsion").set("f", 0, push);
  sim.forces().get("propulsion").set("Dr", 0, Dr);
  sim.forces().get("repulsion").set("k", 0, strength);
  sim.forces().get("repulsion").set("range", 0, range);
  sim.integrator().dt = dt;
  sim.move_centres(true);
  sim.refresh();
  CentreModel(sim.tissue(), sim.topology()).gather();                  // so that the forces on centres are complete
  std::fprintf(out, "{\"k\": %.17g, \"A0\": %.17g, \"p0\": %.17g, \"push\": %.17g, \"Dr\": %.17g, \"dt\": %.17g, \"steps\": %d, \"strength\": %.17g, \"range\": %.17g, ",
               k, A0, p0, push, Dr, dt, steps, strength, range);
  std::fprintf(out, "\"box\": [%.17g, %.17g], \"energy\": %.17g,\n", sim.tissue().box().lx(), sim.tissue().box().ly(), sim.forces().energy());
  cells(sim, "start");
  if (average)
  {
    double shape = 0.0;
    int samples = 0;
    for (int done = 0; done < steps; done += 100)
    {
      if (sim.run(100) != 100)
        return 1;
      if (2*done < steps)
        continue;
      for (FH fh : sim.tissue().faces())
        shape += fh->data().perim/std::sqrt(fh->data().area);
      samples += sim.num_cells();
    }
    std::fprintf(out, ", \"shape\": %.17g", shape/samples);
  }
  else if (sim.run(steps) != steps)
    return 1;
  sim.refresh();
  CentreModel(sim.tissue(), sim.topology()).gather();
  std::fprintf(out, ", \"time\": %.17g, \"flips\": %d,\n", sim.time(), sim.topology().lasting_flips());
  cells(sim, "end");
  std::fprintf(out, "}\n");
  return std::fclose(out) == 0 ? 0 : 1;
}
