#include <algorithm>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

namespace
{
  // An irregular, frustrated tissue in which every kind of face and every force term is present.
  void prepare(Simulation& sim, bool periodic, Lattice lattice = Lattice::Random)
  {
    TissueSpec spec;
    spec.cells = 80;
    spec.relax = 2;
    spec.lattice = lattice;
    if (periodic)
      sim.create_periodic(spec, 3);
    else
      sim.create_open(spec, 3);
    sim.set_target(0, 1.3, 3.5);
    sim.forces().get("area").set("k", 0, 0.8);
    sim.forces().get("perimeter").set("k", 0, 0.3);
    sim.forces().get("margin").set("wound", 0, 0.4);
    sim.forces().get("margin").set("outline", 0, 0.25);
    // Ablate one interior cell and fuse two others.
    int hole = -1;
    for (FH fh : sim.tissue().faces())
      if (hole < 0 && fh->is_cell() && !sim.tissue().on_outline(fh))
        hole = fh.idx();
    CHECK(sim.ablate_cells({hole}));
    for (EH eh : sim.tissue().edges())
    {
      FH a = eh->he()->face(), b = eh->he()->pair()->face();
      if (a->is_cell() && b->is_cell() && !sim.tissue().on_outline(a) && !sim.tissue().on_outline(b))
      {
        CHECK(sim.fuse_across(eh.idx()));
        break;
      }
    }
    CHECK_VALID(sim);
  }

  double energy(Simulation& sim)
  {
    sim.tissue().update_geometry();
    return sim.forces().energy();
  }
}

TEST("forces are minus the gradient of the energy")
{
  for (bool periodic : {true, false})
  {
    Simulation sim;
    prepare(sim, periodic);
    sim.refresh();
    std::vector<std::pair<int, Vec>> force;
    for (VH vh : sim.tissue().vertices())
      force.emplace_back(vh.idx(), vh->data().force);
    const double h = 1e-6;
    double worst = 0.0;
    Vec total;
    for (const auto& f : force)
    {
      VH vh = sim.tissue().vertex(f.first);
      const Vec r = vh->r;
      Vec g;
      vh->r = r + Vec(h, 0);  g.x = energy(sim);
      vh->r = r - Vec(h, 0);  g.x -= energy(sim);
      vh->r = r + Vec(0, h);  g.y = energy(sim);
      vh->r = r - Vec(0, h);  g.y -= energy(sim);
      vh->r = r;
      worst = std::max(worst, (f.second + (0.5/h)*g).len());
      total += f.second;
    }
    check::report(worst < 1e-7, "force = -dE/dr", __FILE__, __LINE__, std::to_string(worst*1e9) + "e-9");
    CHECK(total.len() < 1e-10);
  }
}

TEST("cell stress is the response of the energy to a strain")
{
  Simulation sim;
  prepare(sim, false);
  sim.refresh();
  SymTensor sum;
  for (FH fh : sim.tissue().faces())
    if (fh->is_cell())
    {
      const SymTensor& s = fh->data().stress;
      sum += SymTensor{fh->data().area*s.xx, fh->data().area*s.xy, fh->data().area*s.yy};
    }
  std::vector<Vec> r0;
  for (VH vh : sim.tissue().vertices())
    r0.push_back(vh->r);
  auto strained = [&](double exx, double exy, double eyy)
  {
    std::size_t k = 0;
    for (VH vh : sim.tissue().vertices())
    {
      const Vec r = r0[k++];
      vh->r = Vec(r.x + exx*r.x + exy*r.y, r.y + exy*r.x + eyy*r.y);
    }
    return energy(sim);
  };
  const double h = 1e-6;
  CHECK_CLOSE(sum.xx, (strained(h, 0, 0) - strained(-h, 0, 0))/(2*h), 1e-6);
  CHECK_CLOSE(sum.yy, (strained(0, 0, h) - strained(0, 0, -h))/(2*h), 1e-6);
  CHECK_CLOSE(2*sum.xy, (strained(0, h, 0) - strained(0, -h, 0))/(2*h), 1e-6);
}

TEST("tension of a junction follows from the perimeters on its two sides")
{
  Simulation sim;
  TissueSpec spec;
  spec.lattice = Lattice::Hexagonal;
  sim.create_periodic(spec, 1);
  sim.set_target(0, 1.0, 3.0);
  sim.forces().get("perimeter").set("k", 0, 0.5);
  sim.refresh();
  const double expected = 2*2*0.5*(std::sqrt(8*std::sqrt(3.0)) - 3.0);
  for (EH eh : sim.tissue().edges())
    CHECK_CLOSE(eh->data().tension, expected, 1e-9);
}

TEST("without activity the energy falls at every step while no junction is very short")
{
  // Once a junction under tension has shrunk to nothing its ends overshoot each other in every step, by
  // an amount proportional to the time step. Normally it flips before that. Here flips are switched off.
  for (bool periodic : {true, false})
  {
    Simulation sim;
    prepare(sim, periodic, Lattice::Hexagonal);
    sim.topology().t1_enabled = false;
    sim.integrator().dt = 0.002;
    double last = energy(sim);
    int steps = 0;
    for (; steps < 1000; steps++)
    {
      double shortest = 1.0;
      for (EH eh : sim.tissue().edges())
        shortest = std::min(shortest, eh->he()->data().len);
      if (shortest < 0.02)
        break;
      CHECK(sim.run(1) == 1);
      const double now = energy(sim);
      CHECK(now < last);
      last = now;
    }
    CHECK(steps > 100);
    CHECK_VALID(sim);
    std::printf("  %d steps\n", steps);
  }
}

TEST("a free tissue relaxes to its preferred area, a confined one cannot")
{
  TissueSpec spec;
  spec.cells = 100;
  spec.lattice = Lattice::Hexagonal;
  const double p0 = std::sqrt(8*std::sqrt(3.0));
  Simulation open, periodic;
  open.create_open(spec, 1);
  periodic.create_periodic(spec, 1);
  for (Simulation* sim : {&open, &periodic})
  {
    sim->set_target(0, 1.2, p0);
    CHECK(sim->run(20000) == 20000);
    sim->refresh();
  }
  CHECK_CLOSE(open.mean_area(), 1.2, 1e-3);
  CHECK(open.forces().energy() < 1e-3);             // still falling, slowly, in the corners of the patch
  CHECK_CLOSE(periodic.mean_area(), 1.0, 1e-9);
  CHECK(periodic.forces().energy() > 1.0);
}

TEST("the target shape index decides between a rigid and a soft tissue")
{
  TissueSpec spec;
  spec.cells = 150;
  spec.relax = 2;
  double energy_per_cell[2], shape[2];
  int i = 0;
  for (double p0 : {3.6, 3.95})
  {
    Simulation sim;
    sim.create_periodic(spec, 5);
    sim.set_target(0, 1.0, p0);
    CHECK(sim.run(60000) == 60000);
    sim.refresh();
    energy_per_cell[i] = sim.forces().energy()/sim.num_cells();
    double q = 0.0;
    for (FH fh : sim.tissue().faces())
      q += fh->data().perim/std::sqrt(fh->data().area)/sim.num_cells();
    shape[i++] = q;
    CHECK_VALID(sim);
  }
  std::printf("  shape index %.3f at p0 = 3.6 and %.3f at p0 = 3.95; energy per cell %.2e and %.2e\n", shape[0], shape[1],
              energy_per_cell[0], energy_per_cell[1]);
  CHECK(shape[0] > 3.65 && energy_per_cell[0] > 1e-3);
  CHECK_CLOSE(shape[1], 3.95, 0.01);
  CHECK(energy_per_cell[1] < 1e-4);                 // still falling: a soft tissue relaxes slowly
}

TEST("noise makes free vertices diffuse with D = T/zeta")
{
  Simulation sim;
  TissueSpec spec;
  spec.cells = 1000;
  spec.lattice = Lattice::Hexagonal;
  sim.create_open(spec, 1);
  sim.forces().get("area").set("k", 0, 0.0);
  sim.forces().get("perimeter").set("k", 0, 0.0);
  sim.topology().t1_enabled = false;
  sim.constraints().enabled = false;
  sim.integrator().temperature = 0.002;
  sim.integrator().friction = 2.0;
  std::vector<Vec> r0;
  for (VH vh : sim.tissue().vertices())
    r0.push_back(vh->r);
  for (int k = 0; k < 40; k++)
  {
    sim.forces().compute();
    CHECK(sim.integrator().step(sim.tissue(), sim.wet(), sim.topology().version(), sim.driver(), sim.growth(), sim.constraints(), sim.rng(), 1.0, sim.integrator().dt).empty());
  }
  double msd = 0.0;
  std::size_t k = 0;
  for (VH vh : sim.tissue().vertices())
    msd += (vh->r - r0[k++]).len2()/r0.size();
  const double expected = 4*0.001*40*sim.integrator().dt;
  CHECK_CLOSE(msd/expected, 1.0, 0.08);
}

TEST("a time step that is too large stops the run and leaves the tissue intact")
{
  Simulation sim;
  TissueSpec spec;
  sim.create_periodic(spec, 1);
  sim.set_target(0, 1.0, 3.0);
  const Vec before = sim.tissue().vertex(0)->r;
  sim.integrator().dt = 5.0;
  CHECK(sim.run(100) == 0);
  CHECK(!sim.message().empty());
  CHECK(sim.tissue().vertex(0)->r.x == before.x);
  sim.integrator().dt = 0.01;
  CHECK(sim.run(100) == 100);
  CHECK(sim.message().empty());
}
