// Wet friction: against its definition, conservation laws and the dry model.

#include <algorithm>
#include <map>
#include <vector>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

namespace
{
  void make(Simulation& sim, bool periodic, int cells, std::uint32_t seed)
  {
    TissueSpec spec;
    spec.cells = cells;
    if (periodic)
      sim.create_periodic(spec, seed);
    else
      sim.create_open(spec, seed);
    sim.set_target(0, 1.0, 3.7);
    sim.refresh();
  }

  void friction(Simulation& sim, double surface, double contact, double side, double shape)
  {
    sim.wet().enabled = true;
    sim.integrator().friction = surface;
    sim.wet().set("contact", 0, contact);
    sim.wet().set("side", 0, side);
    sim.wet().set("shape", 0, shape);
  }

  void some_types(Simulation& sim)
  {
    std::vector<int> cells;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell() && fh.idx() % 3 == 0)
        cells.push_back(fh.idx());
    sim.set_type(cells, 1);
  }

  using Row = std::map<int, double>;

  //! Every difference of velocities that costs power, straight from the definition, as (coefficient, weights of the vertices).
  std::vector<std::pair<double, Row>> rates(Simulation& sim, double surface)
  {
    Tissue& t = sim.tissue();
    std::vector<std::pair<double, Row>> all;
    std::map<int, double> side;
    std::map<int, int> count;
    auto mean = [&](FH fh)
    {
      Row row;
      for (HE he : t.around(fh))
        row[he->from().idx()] += 1.0/fh->nsides;
      return row;
    };
    for (FH fh : t.faces())
    {
      if (!fh->is_cell())
        continue;
      const int type = fh->data().type;
      for (HE he : t.around(fh))
      {
        Row row;
        for (const auto& [i, w] : mean(fh))
          row[i] = -w;
        row[he->from().idx()] += 1.0;
        all.emplace_back(sim.wet().get("shape", type)/fh->nsides, row);
        side[he->from().idx()] += sim.wet().get("side", type);
        count[he->from().idx()]++;
      }
    }
    for (VH vh : t.vertices())
      all.emplace_back(surface, Row{{vh.idx(), 1.0}});
    for (EH eh : t.edges())
    {
      const int i = eh->he()->from().idx(), j = eh->he()->to().idx();
      all.emplace_back(0.5*(side[i]/count[i] + side[j]/count[j]), Row{{i, 1.0}, {j, -1.0}});
      FH a = eh->he()->face(), b = eh->he()->pair()->face();
      if (!a->is_cell() || !b->is_cell())
        continue;
      Row row = mean(a);
      for (const auto& [k, w] : mean(b))
        row[k] -= w;
      all.emplace_back(0.5*(sim.wet().get("contact", a->data().type) + sim.wet().get("contact", b->data().type)), row);
    }
    return all;
  }

  //! Friction force on every vertex at the present velocities, and the power lost.
  std::map<int, Vec> resistance(Simulation& sim, double surface, double* power = nullptr)
  {
    std::map<int, Vec> force;
    double lost = 0.0;
    for (const auto& [c, row] : rates(sim, surface))
    {
      Vec q;
      for (const auto& [i, w] : row)
        q += w*sim.tissue().vertex(i)->data().vel;
      lost += c*q.len2();
      for (const auto& [i, w] : row)
        force[i] += c*w*q;
    }
    if (power)
      *power = lost;
    return force;
  }

  void solve(Simulation& sim)
  {
    const std::string problem = sim.wet().solve(sim.tissue(), sim.integrator().friction, sim.topology().version());
    check::report(problem.empty(), "the equations have a solution", __FILE__, __LINE__, problem);
  }

  double largest_force(Simulation& sim)
  {
    double f = 0.0;
    for (VH vh : sim.tissue().vertices())
      f = std::max(f, vh->data().force.len());
    return f;
  }

  //! Friction balances the forces on every vertex that can move.
  void check_balance(Simulation& sim, double tolerance)
  {
    double power = 0.0, work = 0.0;
    const auto friction = resistance(sim, sim.integrator().friction, &power);
    for (VH vh : sim.tissue().vertices())
    {
      work += dot(vh->data().force, vh->data().vel);
      if (vh->fixed)
        CHECK(vh->data().vel.len() == 0.0);
      else
        CHECK_CLOSE((friction.at(vh.idx()) - vh->data().force).len(), 0.0, tolerance);
    }
    CHECK_CLOSE(work, power, 1e-8*std::max(1.0, power));
    CHECK_CLOSE(sim.wet().power(sim.tissue(), sim.integrator().friction), power, 1e-10*std::max(1.0, power));
  }
}

TEST("wet friction balances the forces")
{
  for (const bool periodic : {true, false})
    for (const double surface : {0.0, 0.5})
      for (const double side : {0.0, 0.3})
      {
        Simulation sim;
        make(sim, periodic, 80, 3);
        some_types(sim);
        friction(sim, surface, 1.0, side, 0.2);
        sim.wet().set("contact", 1, 2.5);
        sim.wet().set("shape", 1, 0.7);
        if (side > 0.0)
          sim.wet().set("side", 1, 0.9);
        solve(sim);
        check_balance(sim, 1e-8*largest_force(sim));
        if (!periodic)
        {
          sim.hold_outline(true);
          sim.refresh();
          solve(sim);
          check_balance(sim, 1e-8*largest_force(sim));
        }
      }
}

TEST("without a surface, a tissue does not move as a whole")
{
  Simulation sim;
  make(sim, true, 80, 5);
  friction(sim, 0.0, 1.0, 0.0, 0.2);
  solve(sim);
  std::vector<Vec> before;
  Vec mean;
  for (VH vh : sim.tissue().vertices())
  {
    before.push_back(vh->data().vel);
    mean += vh->data().vel;
  }
  CHECK_CLOSE(mean.len(), 0.0, 1e-10);
  // A force that is the same everywhere changes nothing.
  for (VH vh : sim.tissue().vertices())
    vh->data().force += Vec(0.3, -0.2);
  solve(sim);
  std::size_t k = 0;
  for (VH vh : sim.tissue().vertices())
    CHECK_CLOSE((vh->data().vel - before[k++]).len(), 0.0, 1e-8);
}

TEST("only the surface: the same as dry friction")
{
  Simulation dry, wet;
  for (Simulation* sim : {&dry, &wet})
  {
    make(*sim, false, 60, 7);
    sim->integrator().friction = 2.0;
  }
  friction(wet, 2.0, 0.0, 0.0, 0.0);
  CHECK(dry.run(200) == 200);
  CHECK(wet.run(200) == 200);
  auto a = dry.tissue().vertices().begin();
  double worst = 0.0;
  for (VH vh : wet.tissue().vertices())
  {
    worst = std::max(worst, ((*a)->r - vh->r).len());
    ++a;
  }
  CHECK_CLOSE(worst, 0.0, 1e-9);
}

TEST("factors from before a T1 give the same velocities as new ones")
{
  Simulation sim;
  make(sim, false, 200, 11);
  sim.set_target(0, 1.0, 3.9);
  sim.forces().get("nematic").set("zeta", 0, 0.5);
  sim.hold_outline(true);
  friction(sim, 0.0, 1.0, 0.0, 0.5);
  sim.integrator().dt = 0.01;
  int compared = 0;
  for (int k = 0; k < 60; k++)
  {
    const int before = sim.topology().events().t1;
    CHECK(sim.run(5) == 5);
    if (sim.topology().events().t1 == before)
      continue;
    sim.refresh();
    solve(sim);
    std::vector<Vec> v;
    for (VH vh : sim.tissue().vertices())
      v.push_back(vh->data().vel);
    check_balance(sim, 1e-7*largest_force(sim));
    WetFriction fresh;
    fresh.set("contact", 0, 1.0);
    fresh.set("shape", 0, 0.5);
    CHECK(fresh.solve(sim.tissue(), 0.0, 1).empty());
    double worst = 0.0, fastest = 0.0;
    std::size_t i = 0;
    for (VH vh : sim.tissue().vertices())
    {
      worst = std::max(worst, (vh->data().vel - v[i++]).len());
      fastest = std::max(fastest, vh->data().vel.len());
    }
    CHECK(worst < 1e-7*fastest);
    compared++;
  }
  CHECK(compared > 10);
  CHECK(sim.wet().factorisations() < sim.steps());
}

TEST("the viscous stress is the derivative of the power")
{
  for (const bool periodic : {true, false})
  {
    Simulation sim;
    make(sim, periodic, 80, 13);
    some_types(sim);
    friction(sim, 0.0, 1.3, 0.4, 0.6);
    sim.wet().set("contact", 1, 0.2);
    sim.wet().set("side", 1, 0.8);
    Tissue& t = sim.tissue();
    auto total = [&]
    {
      sim.wet().add_stress(t);
      SymTensor sum;
      for (FH fh : t.faces())
        if (fh->is_cell())
          sum += fh->data().area*fh->data().viscous;
      return sum;
    };
    if (!periodic)
    {
      // A tissue that is stretched uniformly: power = stress : rate
      const SymTensor rate{0.3, -0.2, 0.1};
      for (VH vh : t.vertices())
        vh->data().vel = rate*vh->r;
      const SymTensor s = total();
      CHECK_CLOSE(s.xx*rate.xx + 2.0*s.xy*rate.xy + s.yy*rate.yy, sim.wet().power(t, 0.0), 1e-9*sim.wet().power(t, 0.0));
      for (VH vh : t.vertices())
        vh->data().vel = Vec(1.0, 2.0);
      const SymTensor none = total();
      CHECK_CLOSE(std::abs(none.xx) + std::abs(none.xy) + std::abs(none.yy), 0.0, 1e-10);
      // Any velocities: the friction forces have the same moment as the stress
      for (VH vh : t.vertices())
        vh->data().vel = Vec(std::sin(3.0*vh->r.x), std::cos(2.0*vh->r.y + vh->r.x));
      SymTensor moment;
      for (const auto& [i, f] : resistance(sim, 0.0))
      {
        const Vec r = t.vertex(i)->r;
        moment += SymTensor{f.x*r.x, 0.5*(f.x*r.y + f.y*r.x), f.y*r.y};
      }
      const SymTensor again = total();
      CHECK_CLOSE(again.xx, moment.xx, 1e-9*std::abs(moment.xx));
      CHECK_CLOSE(again.xy, moment.xy, 1e-9*std::abs(moment.xx));
      CHECK_CLOSE(again.yy, moment.yy, 1e-9*std::abs(moment.xx));
    }
    else
    {
      // Moving the picture across the edge of the box changes nothing
      sim.forces().compute();
      solve(sim);
      const SymTensor a = total();
      for (VH vh : t.vertices())
        vh->r = t.box().wrap(vh->r + Vec(3.7, 1.9));
      t.update_geometry();
      const SymTensor b = total();
      CHECK_CLOSE(a.xx, b.xx, 1e-10*std::abs(a.xx));
      CHECK_CLOSE(a.xy, b.xy, 1e-10*std::abs(a.xx));
      CHECK_CLOSE(a.yy, b.yy, 1e-10*std::abs(a.xx));
    }
    sim.wet().enabled = false;
    const SymTensor off = total();
    CHECK(off.xx == 0.0 && off.xy == 0.0 && off.yy == 0.0);
  }
}

TEST("wet friction that cannot work is refused")
{
  Simulation sim;
  make(sim, false, 60, 17);
  sim.integrator().dt = 0.001;
  friction(sim, 0.0, 1.0, 0.0, 0.0);
  CHECK(sim.run(1) == 0);
  CHECK(!sim.message().empty());
  friction(sim, 0.0, 1.0, 0.0, 0.1);
  CHECK(sim.run(1) == 1);
  friction(sim, 0.0, 1.0, 0.1, 0.0);
  CHECK(sim.run(1) == 1);
  friction(sim, 0.1, 1.0, 0.0, 0.0);
  CHECK(sim.run(1) == 1);
  sim.integrator().temperature = 0.01;
  CHECK(sim.run(1) == 0);
  CHECK(!sim.message().empty());
  sim.integrator().temperature = 0.0;
  sim.wet().enabled = false;
  sim.integrator().friction = 0.0;
  CHECK(sim.run(1) == 0);
}

TEST("changes made by hand go together with wet friction")
{
  for (const bool held : {false, true})
  {
    Simulation sim;
    make(sim, false, 150, 19);
    sim.hold_outline(held);
    friction(sim, 0.0, 1.0, 0.0, 0.5);
    sim.integrator().dt = 0.005;
    double energy = sim.forces().energy();
    CHECK(sim.run(100) == 100);
    CHECK(sim.forces().energy() < energy);
    std::vector<int> cells;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell() && fh->data().rc.len() < 3.0)
        cells.push_back(fh.idx());
    CHECK(sim.divide_cells({cells[0], cells[1]}));
    CHECK(sim.run(100) == 100);
    CHECK(sim.ablate_cells({cells[2]}));
    CHECK(sim.run(100) == 100);
    CHECK(sim.remove_cells({cells[4]}));
    CHECK(sim.run(400) == 400);
    CHECK_VALID(sim);
  }
}
