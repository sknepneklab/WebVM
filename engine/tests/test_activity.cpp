// Self-propulsion against what theory says about it.

#include <algorithm>
#include <map>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

namespace
{
  void make(Simulation& sim, bool periodic, int cells, std::uint32_t seed, Lattice lattice = Lattice::Random)
  {
    TissueSpec spec;
    spec.cells = cells;
    spec.lattice = lattice;
    if (periodic)
      sim.create_periodic(spec, seed);
    else
      sim.create_open(spec, seed);
  }

  void push(Simulation& sim, double f, double Dr)
  {
    sim.forces().get("propulsion").set("f", 0, f);
    sim.forces().get("propulsion").set("Dr", 0, Dr);
  }

  void aim(Simulation& sim, const Vec& n)
  {
    for (FH fh : sim.tissue().faces())
      fh->data().n = n.unit();
  }

  std::map<int, Vec> forces(Simulation& sim)
  {
    std::map<int, Vec> f;
    sim.refresh();
    for (VH vh : sim.tissue().vertices())
      f[vh.idx()] = vh->data().force;
    return f;
  }

  int middle_cell(Simulation& sim)
  {
    int best = -1;
    double nearest = 1e300;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell() && fh->data().rc.len() < nearest)
      {
        nearest = fh->data().rc.len();
        best = fh.idx();
      }
    return best;
  }
}

TEST("the push of a cell is shared equally by its vertices")
{
  for (bool periodic : {true, false})
  {
    Simulation sim;
    make(sim, periodic, 80, 4);
    CHECK(sim.ablate_cells({middle_cell(sim)}));
    const int leaving = middle_cell(sim);
    CHECK(sim.remove_cells({leaving}));
    const auto passive = forces(sim);
    const double energy = sim.forces().energy();
    const double f = 0.7;
    push(sim, f, 0.0);
    const auto active = forces(sim);
    CHECK(sim.forces().energy() == energy);

    std::map<int, Vec> expected;
    int pushing = 0;
    for (FH fh : sim.tissue().faces())
    {
      if (!fh->is_cell() || fh.idx() == leaving)
        continue;
      pushing++;
      CHECK_CLOSE(fh->data().n.len(), 1.0, 1e-12);
      std::vector<int> corners;
      for (HE he : sim.tissue().around(fh))
        corners.push_back(he->to().idx());
      for (int v : corners)
        expected[v] += (f/corners.size())*fh->data().n;
    }
    CHECK(pushing == 78);
    double worst = 0.0;
    for (const auto& [v, total] : active)
      worst = std::max(worst, (total - passive.at(v) - expected[v]).len());
    CHECK_CLOSE(worst, 0.0, 1e-12);
  }
}

TEST("directions start out random and differ between tissues")
{
  Simulation sim;
  make(sim, true, 2000, 1);
  Vec mean, first;
  double mean_xx = 0.0;
  for (FH fh : sim.tissue().faces())
  {
    const Vec n = fh->data().n;
    mean += (1.0/2000)*n;
    mean_xx += n.x*n.x/2000;
  }
  first = sim.tissue().face(0)->data().n;
  CHECK(mean.len() < 0.08);                            // usual size 1/sqrt(2000) = 0.022
  CHECK_CLOSE(mean_xx, 0.5, 0.04);
  make(sim, true, 2000, 2);
  CHECK((sim.tissue().face(0)->data().n - first).len() > 1e-3);
  make(sim, true, 2000, 1);
  CHECK((sim.tissue().face(0)->data().n - first).len() == 0.0);
}

TEST("a tissue whose cells all push the same way drifts with f/(2 friction)")
{
  // A periodic tissue has two vertices per cell, so the push of a cell moves two of them.
  for (Lattice lattice : {Lattice::Random, Lattice::Hexagonal})
  {
    Simulation sim;
    make(sim, true, 100, 5, lattice);
    push(sim, 0.8, 0.0);
    aim(sim, Vec(3.0, 4.0));
    sim.integrator().friction = 2.0;
    sim.constraints().enabled = false;                 // they act on single vertices and would change the mean a little
    Vec moved;
    int vertices = 0;
    for (VH vh : sim.tissue().vertices())
      vertices += vh.idx() >= 0;
    for (int k = 0; k < 100; k++)
    {
      CHECK(sim.run(1) == 1);
      for (VH vh : sim.tissue().vertices())
        moved += (sim.integrator().dt/vertices)*vh->data().vel;
    }
    CHECK_CLOSE(moved.x, 0.6*0.2*sim.time(), 1e-9);
    CHECK_CLOSE(moved.y, 0.8*0.2*sim.time(), 1e-9);
    if (lattice == Lattice::Hexagonal)                 // where the cells move as one body
      for (FH fh : sim.tissue().faces())
        CHECK((fh->data().vel - Vec(0.12, 0.16)).len() < 1e-9);
  }
}

TEST("the velocity of a cell is how far its centre has come in the last steps")
{
  Simulation sim;
  make(sim, true, 150, 9);
  push(sim, 1.0, 0.5);
  CHECK(sim.run(500) == 500);
  std::map<int, Vec> before;
  for (FH fh : sim.tissue().faces())
    before[fh.idx()] = fh->data().rc;
  CHECK(sim.run(10) == 10);
  for (FH fh : sim.tissue().faces())
  {
    const Vec moved = sim.tissue().box().min_image(fh->data().rc - before[fh.idx()]);
    CHECK((fh->data().vel - (0.1/sim.integrator().dt)*moved).len() < 1e-9);
  }
}

TEST("directions forget themselves as exp(-Dr t)")
{
  Simulation sim;
  make(sim, true, 400, 6);
  const double Dr = 0.5;
  push(sim, 1e-9, Dr);                                 // the cells turn but hardly move
  sim.topology().t1_enabled = false;
  sim.integrator().dt = 0.05;
  std::vector<std::vector<Vec>> history;
  for (int k = 0; k <= 400; k++)
  {
    std::vector<Vec> now;
    for (FH fh : sim.tissue().faces())
      now.push_back(fh->data().n);
    history.push_back(now);
    CHECK(sim.run(5) == 5);
  }
  for (int lag : {2, 4, 8, 16})                        // 0.5 to 4 time units
  {
    double c = 0.0;
    int n = 0;
    for (std::size_t k = 0; k + lag < history.size(); k++)
      for (std::size_t i = 0; i < history[k].size(); i++, n++)
        c += dot(history[k][i], history[k + lag][i]);
    CHECK_CLOSE(c/n, std::exp(-Dr*0.25*lag), 0.02);
  }
}

TEST("without a push the directions change nothing")
{
  std::map<int, Vec> end[2];
  for (int i : {0, 1})
  {
    Simulation sim;
    make(sim, true, 100, 7);
    sim.integrator().temperature = 0.005;
    push(sim, 0.0, i*1.0);
    CHECK(sim.run(500) == 500);
    for (VH vh : sim.tissue().vertices())
      end[i][vh.idx()] = vh->r;
  }
  double worst = 0.0;
  for (const auto& [v, r] : end[0])
    worst = std::max(worst, (r - end[1][v]).len());
  CHECK(worst == 0.0);
}

TEST("daughters keep the direction, and fused cells take the mean of theirs")
{
  Simulation sim;
  make(sim, false, 60, 8);
  const int id = middle_cell(sim);
  const Vec n = sim.tissue().face(id)->data().n;
  CHECK(sim.divide_cells({id}));
  std::vector<int> daughters;
  for (FH fh : sim.tissue().faces())
    if (fh->is_cell() && (fh->data().n - n).len() < 1e-14)
      daughters.push_back(fh.idx());
  CHECK(daughters.size() == 2);
  sim.tissue().face(daughters[0])->data().n = Vec(1.0, 0.0);
  sim.tissue().face(daughters[1])->data().n = Vec(0.0, 1.0);
  CHECK(sim.fuse_cells(daughters));
  int found = 0;
  for (FH fh : sim.tissue().faces())
    found += fh->is_cell() && (fh->data().n - Vec(1.0, 1.0).unit()).len() < 1e-14;
  CHECK(found == 1);
  CHECK_VALID(sim);
}
