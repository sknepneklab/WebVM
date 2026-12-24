// Long runs under conditions that used to break something.

#include <algorithm>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

namespace
{
  struct Conditions
  {
    bool periodic;
    double A0, p0, temperature, purse;
    double push = 0.0;                                 // force per cell; twice the speed of a tissue that moves as one
  };

  //! Run with a cut now and then. Every 20 steps the mesh must be sound and no cell folded.
  void soak(const Conditions& c, std::uint32_t seed)
  {
    Simulation sim;
    TissueSpec spec;
    spec.cells = 120;
    if (c.periodic)
      sim.create_periodic(spec, seed);
    else
      sim.create_open(spec, seed);
    sim.set_target(0, c.A0, c.p0);
    sim.forces().get("perimeter").set("k", 0, 0.4);
    sim.forces().get("margin").set("wound", 0, c.purse);
    sim.integrator().temperature = c.temperature;
    sim.forces().get("propulsion").set("f", 0, c.push);
    sim.forces().get("propulsion").set("Dr", 0, 0.5);
    RNG rng(seed);
    int folded = 0;
    for (int k = 0; k < 125; k++)
    {
      if (k % 35 == 15)
        sim.ablate_cells({rng.lrnd(120)});
      if (sim.run(20) < 20)
      {
        check::report(false, "the run is not interrupted", __FILE__, __LINE__, sim.message());
        return;
      }
      CHECK_VALID(sim);
      folded += sim.num_folded() > 0;
    }
    // A flip or a cut can leave a crossing that takes a moment to come apart.
    check::report(folded <= 2, "nothing stays folded", __FILE__, __LINE__, std::to_string(folded));
    CHECK(sim.num_folded() == 0);
  }

  void soak_all(bool periodic, double p0)
  {
    for (double A0 : {0.8, 1.0, 1.3})
      for (double temperature : {0.0, 0.003})
        for (double purse : {0.0, 0.6})
          for (std::uint32_t seed = 1; seed <= 2; seed++)
            soak({periodic, A0, p0, temperature, purse}, seed);
  }
}

TEST("periodic tissues survive cuts and noise when tense") { soak_all(true, 3.0); }
TEST("periodic tissues survive cuts and noise near the transition") { soak_all(true, 3.7); }
TEST("periodic tissues survive cuts and noise when soft") { soak_all(true, 3.9); }
TEST("open tissues survive cuts and noise when tense") { soak_all(false, 3.0); }
TEST("open tissues survive cuts and noise near the transition") { soak_all(false, 3.7); }
TEST("open tissues survive cuts and noise when soft") { soak_all(false, 3.9); }

TEST("tissues survive cuts while their cells push themselves")
{
  for (bool periodic : {true, false})
    for (double p0 : {3.4, 3.7, 3.9})
      for (double push : {0.4, 0.8})
        for (std::uint32_t seed = 1; seed <= 2; seed++)
          soak({periodic, 1.0, p0, 0.0, 0.3, push}, seed);
}

TEST("lasting flips count changes of contact, not flips back and forth")
{
  Simulation sim;
  TissueSpec spec;
  spec.cells = 150;
  sim.create_periodic(spec, 1);
  sim.set_target(0, 1.0, 3.95);
  sim.integrator().temperature = 0.002;
  auto contact = [&](int edge)
  {
    HE he = sim.tissue().edge(edge)->he();
    const int a = he->face().idx(), b = he->pair()->face().idx();
    return std::make_pair(std::min(a, b), std::max(a, b));
  };
  std::vector<std::pair<int, int>> start;
  for (int e = 0; e < 450; e++)
    start.push_back(contact(e));
  sim.run(5000);
  int changed = 0;
  for (int e = 0; e < 450; e++)
    changed += contact(e) != start[e];
  const auto& events = sim.topology().events();
  std::printf("  %d flips, %d of them undone again, %d lasting, %d junctions between other cells than at the start\n", events.t1,
              events.t1_undone, sim.topology().lasting_flips(), changed);
  CHECK(events.t1_undone > 20);
  CHECK(sim.topology().lasting_flips() >= changed);
  CHECK(sim.topology().lasting_flips() < events.t1/2);
}

TEST("how far cells move does not depend much on the length at which junctions flip")
{
  double msd[2] = {0.0, 0.0};
  for (int k = 0; k < 2; k++)
    for (std::uint32_t seed = 1; seed <= 4; seed++)
    {
      Simulation sim;
      TissueSpec spec;
      spec.cells = 64;
      sim.create_periodic(spec, seed);
      sim.set_target(0, 1.0, 4.0);
      sim.set_t1_lengths(k == 0 ? 0.03 : 0.015, k == 0 ? 0.045 : 0.0225);
      sim.integrator().temperature = 0.005;
      sim.integrator().dt = 0.005;
      sim.run(5000);
      std::vector<Vec> last, sum(64);
      for (int c = 0; c < 64; c++)
        last.push_back(sim.tissue().face(c)->data().rc);
      for (int i = 0; i < 300; i++)
      {
        CHECK(sim.run(100) == 100);
        for (int c = 0; c < 64; c++)
        {
          const Vec r = sim.tissue().face(c)->data().rc;
          sum[c] += sim.tissue().box().min_image(r - last[c]);
          last[c] = r;
        }
      }
      Vec drift;
      for (const Vec& s : sum)
        drift += (1.0/64)*s;
      for (const Vec& s : sum)
        msd[k] += (s - drift).len2()/256;
    }
  std::printf("  mean square displacement %.3f for flips at 0.03, %.3f for flips at 0.015\n", msd[0], msd[1]);
  CHECK(msd[1] > 0.6*msd[0] && msd[1] < 1.4*msd[0]);
}

TEST("strong noise does not stop a run that has a suitable time step")
{
  for (double p0 : {3.4, 4.0})
  {
    Simulation sim;
    TissueSpec spec;
    spec.cells = 100;
    sim.create_periodic(spec, 1);
    sim.set_target(0, 1.0, p0);
    sim.integrator().dt = 0.02;
    sim.integrator().temperature = 0.03;
    CHECK(sim.run(20000) == 20000);
    CHECK(sim.message().empty());
    CHECK_VALID(sim);
  }
}

TEST("noise that is too strong for the time step is refused before anything moves")
{
  Simulation sim;
  TissueSpec spec;
  spec.cells = 100;
  sim.create_periodic(spec, 1);
  const Vec before = sim.tissue().vertex(5)->r;
  sim.integrator().temperature = 1.0;
  CHECK(sim.run(10) == 0);
  CHECK(sim.message().find("noise") != std::string::npos);
  CHECK((sim.tissue().vertex(5)->r - before).len() == 0.0);
  sim.integrator().temperature = 0.01;
  CHECK(sim.run(10) == 10);
}
