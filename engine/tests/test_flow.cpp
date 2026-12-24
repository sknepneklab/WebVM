// The averaged flow, and the statistics of links between neighbours.

#include <algorithm>
#include <map>

#include "check.hpp"
#include "snapshot.hpp"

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

  //! Move every vertex of an open tissue by the map r -> r + L r.
  void deform(Simulation& sim, double xx, double xy, double yx, double yy)
  {
    for (VH vh : sim.tissue().vertices())
      vh->r += Vec(xx*vh->r.x + xy*vh->r.y, yx*vh->r.x + yy*vh->r.y);
    sim.tissue().update_geometry();
  }
}

TEST("a tissue that drifts as a whole flows uniformly")
{
  for (bool periodic : {true, false})
  {
    Simulation sim;
    make(sim, periodic, 200, 3);
    sim.forces().get("propulsion").set("f", 0, 0.4);
    sim.forces().get("propulsion").set("Dr", 0, 0.0);
    for (FH fh : sim.tissue().faces())
      fh->data().n = Vec(0.6, 0.8);
    sim.integrator().dt = 0.02;
    CHECK(sim.run(1500) == 1500);
    const FlowField field(sim.tissue(), sim.flow(), 1.5);
    Vec mean;
    int n = 0;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell())
      {
        mean += sim.flow().velocity(fh);
        n++;
      }
    mean = (1.0/n)*mean;
    if (periodic)
    {
      CHECK_CLOSE(mean.x, 0.2*0.6, 0.002);             // f/2 for each of the two vertices per cell
      CHECK_CLOSE(mean.y, 0.2*0.8, 0.002);
    }
    for (const Vec& r : {Vec(0, 0), Vec(3, -2), Vec(-4, 1)})
    {
      const auto s = field.at(sim.tissue().box().wrap(sim.tissue().face(0)->data().rc + r));
      if (periodic)
      {
        CHECK(s.inside);
        CHECK((s.v - mean).len() < 0.01);
        CHECK(std::fabs(s.divergence) < 0.01 && std::fabs(s.rotation) < 0.01);
      }
    }
    CHECK(field.at(Vec(1000, 0)).inside == periodic);
  }
}

TEST("the running mean weighs velocities by how long ago they were")
{
  Simulation sim;
  make(sim, false, 60, 1);
  Tissue& t = sim.tissue();
  Flow flow;
  flow.memory = 2.0;
  flow.start(t);
  FH fh = t.face(5);
  CHECK(flow.velocity(fh).len() == 0.0);
  auto move = [&](const Vec& v, int times)
  {
    for (int k = 0; k < times; k++)
    {
      for (VH vh : t.vertices())
        vh->r += 0.01*v;
      t.update_geometry();
      flow.step(t, 0.01);
    }
  };
  move(Vec(1, 0), 50);
  CHECK_CLOSE(flow.velocity(fh).x, 1.0, 1e-10);        // also right at the start, when there is little to average over
  move(Vec(0, 1), 100);
  const double a = std::exp(-0.5)*(1.0 - std::exp(-0.25)), b = 1.0 - std::exp(-0.5);
  CHECK_CLOSE(flow.velocity(fh).x, a/(a + b), 1e-10);
  CHECK_CLOSE(flow.velocity(fh).y, b/(a + b), 1e-10);
  // A jump that is not a motion does not count.
  for (VH vh : t.vertices())
    vh->r += Vec(5, 5);
  t.update_geometry();
  flow.skip(t);
  move(Vec(0, 1), 1000);
  CHECK_CLOSE(flow.velocity(fh).y, 1.0, 0.01);
}

TEST("divergence and rotation of the smooth flow are its exact gradient")
{
  Simulation sim;
  make(sim, true, 400, 2);
  Tissue& t = sim.tissue();
  sim.integrator().dt = 0.02;
  sim.integrator().temperature = 0.001;
  sim.run(200);
  const FlowField field(t, sim.flow(), 1.5);
  const double h = 1e-4;
  for (const Vec& r : {Vec(0.3, 0.2), Vec(-9.99, 4.0), Vec(6.0, 9.9)})
  {
    const Vec x1 = field.at(t.box().wrap(r - Vec(h, 0))).v, x2 = field.at(t.box().wrap(r + Vec(h, 0))).v;
    const Vec y1 = field.at(t.box().wrap(r - Vec(0, h))).v, y2 = field.at(t.box().wrap(r + Vec(0, h))).v;
    const auto s = field.at(r);
    CHECK_CLOSE(s.divergence, (x2.x - x1.x + y2.y - y1.y)/(2*h), 1e-5);
    CHECK_CLOSE(s.rotation, (x2.y - x1.y - y2.x + y1.x)/(2*h), 1e-5);
  }

  // A swirl: rotation twice the angular velocity, no divergence.
  Simulation disc;
  make(disc, false, 800, 1);
  Flow flow;
  flow.start(disc.tissue());
  for (FH fh : disc.tissue().faces())
    fh->data().flow = 0.1*fh->data().rc.ez_cross_v();
  for (int k = 0; k < 10; k++)
    flow.step(disc.tissue(), 1e-9);                    // gives the stored values their weight without changing them
  for (FH fh : disc.tissue().faces())
    fh->data().flow = 0.1*fh->data().rc.ez_cross_v();
  const FlowField swirl(disc.tissue(), flow, 1.5);
  const Vec there(3, 2);
  const auto s = swirl.at(there);
  const double scale = s.v.len()/(0.1*there.len());    // the weight divides all of them
  CHECK_CLOSE(s.rotation/scale, 0.2, 0.02);
  CHECK_CLOSE(s.divergence/scale, 0.0, 0.02);
}

TEST("the flow on a grid stops at the edge of the tissue")
{
  Simulation sim;
  make(sim, false, 500, 1);
  Snapshot::FlowGrid grid;
  Snapshot::flow_grid(sim, 1.0, 1.0, grid);
  CHECK(static_cast<int>(grid.v.size()) == 2*grid.nx*grid.ny);
  const double R = std::sqrt(500/M_PI);
  for (int j = 0; j < grid.ny; j++)
    for (int i = 0; i < grid.nx; i++)
    {
      const double r = Vec(grid.x0 + i*grid.dx, grid.y0 + j*grid.dy).len();
      const bool inside = !std::isnan(grid.v[2*(j*grid.nx + i)]);
      CHECK(r > R + 1.0 ? !inside : r > R - 1.0 || inside);
    }
  make(sim, true, 500, 1);
  Snapshot::flow_grid(sim, 2.0, 1.0, grid);
  CHECK_CLOSE(grid.nx*grid.dx, sim.tissue().box().a().x, 1e-9);
  for (float v : grid.v)
    CHECK(!std::isnan(v));
}

TEST("a uniform deformation is all strain and rotation, without rearrangement")
{
  Simulation sim;
  make(sim, false, 200, 7);
  Graner g;
  const double e = 1e-4;
  g.start(sim.tissue(), 1.0);
  g.interval = 100.0;
  g.step(sim.tissue(), 0.5);
  deform(sim, 2*e, 3*e, -e, -e);                       // symmetric part (2, 1, -1) e, rotation (-1 - 3)/2 e
  g.compare(sim.tissue());
  CHECK(g.ready());
  for (FH fh : sim.tissue().faces())
  {
    if (!fh->is_cell())
      continue;
    const LinkSums* s = g.sums(fh);
    CHECK(s != nullptr);
    const SymTensor v = s->total_rate(), p = s->rearrangement_rate();
    CHECK_CLOSE(v.xx, 4*e, 1e-3*e*10);
    CHECK_CLOSE(v.xy, 2*e, 1e-3*e*10);
    CHECK_CLOSE(v.yy, -2*e, 1e-3*e*10);
    CHECK_CLOSE(s->rotation_rate(), -4*e, 1e-3*e*10);
    CHECK(p.xx == 0.0 && p.xy == 0.0 && p.yy == 0.0);
  }
  CHECK_CLOSE(g.all().total.xx, 2*e, 0.01*e);
  CHECK_CLOSE(g.all().total.yy, -e, 0.01*e);

  // In a honeycomb the strain is that of the deformation, starting from none. Volume changes count as well.
  make(sim, true, 100, 1, Lattice::Hexagonal);
  FH fh = sim.tissue().face(0);
  SymTensor u = Graner::links(sim.tissue(), fh).strain(1.0);
  CHECK(std::fabs(u.xx) + std::fabs(u.xy) + std::fabs(u.yy) < 1e-9);
  LinkSums stretched;
  for (int k = 0; k < 6; k++)
  {
    const double a = std::sqrt(2.0/std::sqrt(3.0));
    stretched.after += outer(Vec(std::exp(0.3)*a*std::cos(k*M_PI/3), std::exp(-0.1)*a*std::sin(k*M_PI/3)));
    stretched.n_after += 1.0;
  }
  u = stretched.strain(1.0);
  CHECK_CLOSE(u.xx, 0.3, 1e-12);
  CHECK_CLOSE(u.yy, -0.1, 1e-12);
}

TEST("a change of texture is the sum of links that stretch and links that change")
{
  Simulation sim;
  make(sim, true, 200, 5);
  sim.set_target(0, 1.0, 3.8);
  sim.integrator().dt = 0.02;
  sim.integrator().temperature = 0.002;
  sim.graner().interval = 10.0;
  sim.graner().memory = 0.0;
  sim.graner().start(sim.tissue(), 1.0);
  CHECK(sim.run(500) == 500);
  CHECK(sim.graner().ready());
  int changed = 0;
  for (FH fh : sim.tissue().faces())
  {
    const LinkSums* s = sim.graner().sums(fh);
    CHECK(s != nullptr);
    CHECK_CLOSE(s->after.xx - s->before.xx, 10*(2*s->cxx + s->changed.xx), 1e-12);
    CHECK_CLOSE(s->after.xy - s->before.xy, 10*(s->cxy + s->cyx + s->changed.xy), 1e-12);
    CHECK_CLOSE(s->after.yy - s->before.yy, 10*(2*s->cyy + s->changed.yy), 1e-12);
    CHECK(s->n_after == fh->nsides);
    changed += s->changed.trace() != 0.0;
  }
  CHECK(changed > 10);
  CHECK(sim.topology().lasting_flips() > 0);

  // Two cells side by side along x lose contact and those above and below come together. A lost link along x stands
  // for a tissue that has become longer along x, a new one along y for a tissue that has become shorter along y.
  make(sim, true, 100, 1, Lattice::Hexagonal);
  Graner g;
  g.start(sim.tissue(), 1.0);
  g.interval = 100.0;
  for (EH eh : sim.tissue().edges())
    if (std::fabs(eh->he()->data().l.x) < 1e-6)
    {
      CHECK(sim.topology().flip_junction(eh.idx()) == T1Result::Done);
      break;
    }
  g.step(sim.tissue(), 1.0);
  g.compare(sim.tissue());
  CHECK(g.all().rearranged.xx > 0.001);
  CHECK(g.all().rearranged.yy < -0.001);
}

TEST("rates are averaged over time")
{
  Simulation sim;
  make(sim, false, 60, 1);
  Tissue& t = sim.tissue();
  Graner g;
  g.memory = 2.0;
  g.start(t, 1.0);
  auto stretch = [&](double rate, int times)
  {
    for (int k = 0; k < times; k++)
    {
      deform(sim, rate, 0, 0, -rate);
      g.step(t, 1.0);
    }
  };
  stretch(1e-5, 40);
  CHECK_CLOSE(g.sums(t.face(5))->total_rate().xx, 1e-5, 1e-7);
  stretch(3e-5, 1);
  CHECK_CLOSE(g.sums(t.face(5))->total_rate().xx, 1e-5 + 2e-5*(1.0 - std::exp(-0.5)), 1e-7);
  stretch(3e-5, 40);
  CHECK_CLOSE(g.sums(t.face(5))->total_rate().xx, 3e-5, 1e-7);
  CHECK_CLOSE(g.all().total.xx, 40e-5 + 41*3e-5, 1e-5);
}

TEST("tensors come one per cell or as means over squares")
{
  Simulation sim;
  make(sim, false, 300, 2);
  sim.forces().get("nematic").set("zeta", 0, 0.3);
  sim.integrator().dt = 0.02;
  sim.graner().interval = 1.0;
  std::vector<float> cells, squares;
  Snapshot::tensors(sim, "rate", 0.0, cells);
  CHECK(cells.empty());                                // nothing to compare with yet
  sim.run(120);
  sim.refresh();
  for (const char* name : {"stress", "active", "strain", "rate", "rearrangement"})
  {
    Snapshot::tensors(sim, name, 0.0, cells);
    Snapshot::tensors(sim, name, 3.0, squares);
    CHECK(cells.size() % 5 == 0 && squares.size() % 5 == 0);
    CHECK(cells.size() > 5*200 && cells.size() <= 5*300);
    CHECK(squares.size() > 5*20 && squares.size() < 5*60);
    for (float v : squares)
      CHECK(std::isfinite(v));
  }
  // One square over everything gives the mean stress, weighted by area.
  Snapshot::tensors(sim, "stress", 1000.0, squares);
  CHECK(squares.size() == 5);
  double sum = 0.0, area = 0.0;
  for (FH fh : sim.tissue().faces())
    if (fh->is_cell())
    {
      sum += fh->data().area*fh->data().stress.xx;
      area += fh->data().area;
    }
  CHECK_CLOSE(squares[2], sum/area, 1e-5);
  bool refused = false;
  try { Snapshot::tensors(sim, "nonsense", 1.0, squares); }
  catch (const std::invalid_argument&) { refused = true; }
  CHECK(refused);
}
