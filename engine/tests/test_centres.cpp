// The active vertex model: forces on centres, contacts, and what a tissue of centres can and cannot do.

#include <algorithm>
#include <map>
#include <set>

#include "check.hpp"
#include "simulation.hpp"
#include "voronoi.hpp"

using namespace webvm;

namespace
{
  void make(Simulation& sim, int cells, std::uint32_t seed, double p0 = 3.8, int relax = 2, double aspect = 1.0)
  {
    TissueSpec spec;
    spec.cells = cells;
    spec.relax = relax;
    spec.aspect = aspect;
    sim.create_periodic(spec, seed);
    sim.set_target(0, 1.0, p0);
    sim.move_centres(true);
  }

  void repel(Simulation& sim, double k, double range)
  {
    sim.forces().get("repulsion").set("k", 0, k);
    sim.forces().get("repulsion").set("range", 0, range);
  }

  void push(Simulation& sim, double f, double Dr)
  {
    sim.forces().get("propulsion").set("f", 0, f);
    sim.forces().get("propulsion").set("Dr", 0, Dr);
  }

  std::set<std::pair<int, int>> contacts(Simulation& sim)
  {
    std::set<std::pair<int, int>> all;
    for (EH eh : sim.tissue().edges())
      all.insert(std::minmax(eh->he()->face().idx(), eh->he()->pair()->face().idx()));
    return all;
  }

  //! Compare the tissue with the Voronoi polygons of its centres, worked out from scratch.
  double off(Simulation& sim)
  {
    Tissue& t = sim.tissue();
    std::vector<Vec> seeds;
    std::vector<FH> cells;
    for (FH fh : t.faces())
    {
      seeds.push_back(fh->data().centre);
      cells.push_back(fh);
    }
    const Tessellation v = voronoi(seeds, t.box().lx(), t.box().ly());
    double worst = 0.0;
    for (std::size_t k = 0; k < cells.size(); k++)
      for (HE he : t.around(cells[k]))
      {
        double nearest = 1e300;
        for (int p : v.polygons[k])
          nearest = std::min(nearest, t.box().min_image(v.points[p] - he->from()->r).len());
        worst = std::max(worst, nearest);
      }
    return worst;
  }

  //! Forces on the centres, and what they should be: the change of the energy when a centre moves.
  double worst_force(Simulation& sim)
  {
    CentreModel model(sim.tissue(), sim.topology());
    sim.forces().compute();
    model.gather();
    std::vector<FH> cells;
    std::vector<Vec> force;
    for (FH fh : sim.tissue().faces())
    {
      cells.push_back(fh);
      force.push_back(fh->data().force);
      fh->data().vel = Vec();
    }
    constexpr double h = 1e-6;
    double worst = 0.0;
    auto energy = [&](FH fh, const Vec& way)
    {
      fh->data().vel = way;
      CHECK(model.move(h));
      const double e = sim.forces().energy();
      fh->data().vel = -way;
      CHECK(model.move(h));
      fh->data().vel = Vec();
      return e;
    };
    for (std::size_t k = 0; k < cells.size(); k++)
      for (const Vec& way : {Vec(1.0, 0.0), Vec(0.0, 1.0)})
      {
        const double slope = (energy(cells[k], way) - energy(cells[k], -way))/(2.0*h);
        worst = std::max(worst, std::fabs(slope + dot(force[k], way)));
      }
    return worst;
  }
}

TEST("centres take over a new tissue without changing it")
{
  Simulation sim;
  TissueSpec spec;
  spec.cells = 120;
  sim.create_periodic(spec, 3);
  std::vector<Vec> before;
  for (VH vh : sim.tissue().vertices())
    before.push_back(vh->r);
  const auto old = contacts(sim);
  sim.move_centres(true);
  CHECK(sim.centre_model().enabled);
  CHECK(contacts(sim) == old);
  double most = 0.0;
  std::size_t k = 0;
  for (VH vh : sim.tissue().vertices())
    most = std::max(most, sim.tissue().box().min_image(vh->r - before[k++]).len());
  CHECK_CLOSE(most, 0.0, 1e-12);
  CHECK_VALID(sim);
}

TEST("centres take over a tissue that has moved, and give it back")
{
  Simulation sim;
  TissueSpec spec;
  spec.cells = 100;
  sim.create_periodic(spec, 5);
  sim.set_target(0, 1.0, 3.9);
  push(sim, 0.5, 0.5);
  CHECK(sim.run(1500) == 1500);
  std::vector<Vec> middle;
  std::vector<std::uint32_t> uid;
  for (FH fh : sim.tissue().faces())
  {
    middle.push_back(fh->data().rc);
    uid.push_back(fh->uid);
  }
  sim.move_centres(true);
  CHECK_VALID(sim);
  CHECK_CLOSE(off(sim), 0.0, 1e-9);
  std::size_t k = 0;
  for (FH fh : sim.tissue().faces())
  {
    CHECK_CLOSE(sim.tissue().box().min_image(fh->data().centre - middle[k]).len(), 0.0, 1e-12);
    CHECK(fh->uid == uid[k]);
    k++;
  }
  CHECK(sim.run(500) == 500);
  CHECK_CLOSE(off(sim), 0.0, 1e-9);
  sim.move_centres(false);
  CHECK(!sim.centre_model().enabled);
  CHECK(sim.run(500) == 500);
  CHECK_VALID(sim);
  CHECK_CLOSE(sim.mean_area(), 1.0, 1e-12);
}

TEST("forces on centres are minus the gradient of the energy")
{
  for (double aspect : {1.0, 1.7})
  {
    Simulation sim;
    make(sim, 60, 11, 3.7, 1, aspect);
    sim.set_target(0, 0.9, 3.7);
    CHECK(worst_force(sim) < 1e-7);
  }
}

TEST("the same with two types of cells")
{
  Simulation sim;
  make(sim, 60, 12, 3.6, 1);
  std::vector<int> some;
  for (FH fh : sim.tissue().faces())
    if (fh.idx() % 3 == 0)
      some.push_back(fh.idx());
  sim.set_type(some, 1);
  sim.set_target(1, 1.4, 4.0);
  sim.forces().get("area").set("k", 1, 2.0);
  sim.forces().get("perimeter").set("k", 1, 0.3);
  CHECK(worst_force(sim) < 1e-7);
}

TEST("the same if the centres repel each other")
{
  for (double range : {0.9, 1.6})                      // neighbours only, and beyond them
  {
    Simulation sim;
    make(sim, 60, 13, 3.7, 0);
    const double e = sim.forces().energy();
    repel(sim, 1.5, range);
    CHECK(sim.forces().energy() > e);
    CHECK(worst_force(sim) < 1e-7);
  }
}

TEST("the repulsion acts between all centres within its range, and only there")
{
  Simulation sim;
  make(sim, 60, 13, 3.7, 0);
  Tissue& t = sim.tissue();
  const double bare = sim.forces().energy();
  repel(sim, 2.0, 1.7);
  double expected = 0.0;
  for (FH a : t.faces())
    for (FH b : t.faces())
      if (a.idx() < b.idx())
        expected += std::pow(std::max(0.0, 1.7 - t.box().min_image(a->data().centre - b->data().centre).len()), 2);
  CHECK_CLOSE(sim.forces().energy() - bare, expected, 1e-9);
  sim.move_centres(false);
  CHECK_CLOSE(sim.forces().energy(), bare, 1e-12);     // the vertex model has no such thing
}

TEST("centres that come too close get shorter steps")
{
  double nearest[2] = {1.0, 1.0}, time[2];
  for (int which : {0, 1})                             // without and with repulsion
  {
    Simulation sim;
    make(sim, 100, 7, 3.9);
    push(sim, 1.0, 0.5);
    repel(sim, 5.0*which, 0.4);
    for (int m = 0; m < 100; m++)
    {
      CHECK(sim.run(20) == 20);
      for (EH eh : sim.tissue().edges())
        nearest[which] = std::min(nearest[which], sim.tissue().box().min_image(eh->he()->face()->data().centre - eh->he()->pair()->face()->data().centre).len());
    }
    CHECK_VALID(sim);
    CHECK_CLOSE(off(sim), 0.0, 1e-8);
    time[which] = sim.time();
  }
  CHECK(nearest[0] < 0.05);
  CHECK(nearest[1] > 2.0*nearest[0]);
  CHECK(time[0] < time[1] && time[1] <= 20.0 + 1e-9);
  CHECK(time[1] > 19.0);
}

TEST("moving centres keep the polygons those of Voronoi")
{
  for (double f : {0.2, 2.0})                          // strong enough in the second case to need new contacts from scratch
  {
    Simulation sim;
    make(sim, 150, 7, 3.9);
    push(sim, f, 0.5);
    for (int k = 0; k < 10; k++)
    {
      CHECK(sim.run(300) == 300);
      CHECK_VALID(sim);
      CHECK_CLOSE(off(sim), 0.0, 1e-8);
      CHECK(sim.num_folded() == 0);
      CHECK_CLOSE(sim.mean_area(), 1.0, 1e-12);
    }
    CHECK(sim.topology().events().t1 > 0);
    if (f > 1.0)
      CHECK(sim.centre_model().rebuilt() > 0);
  }
}

TEST("working out the contacts from scratch keeps cells, junctions and myosin")
{
  Simulation sim;
  make(sim, 100, 8, 3.7);
  Tissue& t = sim.tissue();
  double value = 0.0;
  std::map<std::pair<int, int>, std::pair<int, double>> sides;     // cell and neighbour -> junction and myosin
  for (EH eh : t.edges())
    for (HE he : {eh->he(), eh->he()->pair()})
    {
      he->data().myo = value += 0.001;
      sides[{he->face().idx(), he->pair()->face().idx()}] = {eh.idx(), he->data().myo};
    }
  std::vector<Vec> seeds;
  std::vector<FH> cells;
  for (FH fh : t.faces())
  {
    auto& d = fh->data();
    if (fh.idx() == 50)
      d.centre = t.box().wrap(d.centre + Vec(0.6, 0.2));            // it gets some other neighbours
    seeds.push_back(d.centre);
    cells.push_back(fh);
  }
  const Tessellation v = voronoi(seeds, t.box().lx(), t.box().ly());
  const int t1 = sim.topology().events().t1;
  sim.topology().rewire(cells, v.points, v.polygons);
  CHECK_VALID(sim);
  int kept = 0, fresh = 0;
  for (EH eh : t.edges())
    for (HE he : {eh->he(), eh->he()->pair()})
    {
      auto old = sides.find({he->face().idx(), he->pair()->face().idx()});
      if (old == sides.end())
      {
        fresh++;
        CHECK(he->data().myo < 0.0);                                // it still has to get some
        continue;
      }
      kept++;
      CHECK(old->second.first == eh.idx());
      CHECK(old->second.second == he->data().myo);
    }
  CHECK(kept + fresh == 600);
  CHECK(fresh > 0 && fresh < 40);
  CHECK(sim.topology().events().t1 - t1 == fresh/2);
}

TEST("polygons that do not fit together are refused")
{
  Simulation sim;
  make(sim, 40, 8);
  std::vector<Vec> seeds;
  std::vector<FH> cells;
  for (FH fh : sim.tissue().faces())
  {
    seeds.push_back(fh->data().centre);
    cells.push_back(fh);
  }
  Tessellation v = voronoi(seeds, sim.tissue().box().lx(), sim.tissue().box().ly());
  const auto before = contacts(sim);
  std::swap(v.polygons[3][0], v.polygons[3][1]);
  bool refused = false;
  try { sim.topology().rewire(cells, v.points, v.polygons); }
  catch (const std::exception&) { refused = true; }
  CHECK(refused);
  CHECK(contacts(sim) == before);
  CHECK_VALID(sim);
}

TEST("two centres at the same point are refused")
{
  Simulation sim;
  make(sim, 40, 9);
  CentreModel model(sim.tissue(), sim.topology());
  Tissue& t = sim.tissue();
  for (FH fh : t.faces())
    fh->data().vel = Vec();
  t.face(0)->data().vel = t.box().min_image(t.face(1)->data().centre - t.face(0)->data().centre);
  const Vec before = t.face(0)->data().centre;
  CHECK(!model.move(1.0));
  CHECK_CLOSE((t.face(0)->data().centre - before).len(), 0.0, 1e-12);
  CHECK_VALID(sim);
  CHECK_CLOSE(off(sim), 0.0, 1e-9);
}

TEST("a lone direction moves all centres with the speed f/zeta")
{
  Simulation sim;
  make(sim, 64, 4, 3.6);
  sim.relax(4000);
  push(sim, 0.3, 0.0);
  sim.integrator().friction = 2.0;
  for (FH fh : sim.tissue().faces())
    fh->data().n = Vec(0.6, 0.8);
  std::vector<Vec> before;
  for (FH fh : sim.tissue().faces())
    before.push_back(fh->data().centre);
  CHECK(sim.run(200) == 200);                          // for a time of 2
  std::size_t k = 0;
  Vec mean;
  for (FH fh : sim.tissue().faces())
    mean += (1.0/64)*sim.tissue().box().min_image(fh->data().centre - before[k++]);
  CHECK_CLOSE(mean.x, 0.18, 1e-9);
  CHECK_CLOSE(mean.y, 0.24, 1e-9);
}

TEST("without activity the energy of centres falls, and they come to rest")
{
  Simulation sim;
  make(sim, 100, 21, 3.7, 0);
  double e = sim.forces().energy();
  for (int k = 0; k < 20; k++)
  {
    CHECK(sim.run(50) == 50);
    const double now = sim.forces().energy();
    CHECK(now <= e + 1e-12);
    e = now;
  }
  CHECK(sim.relax(20000));
  const double rest = sim.forces().energy();
  CHECK(rest <= e);
  CHECK_CLOSE(off(sim), 0.0, 1e-9);
  CHECK(sim.run(200) == 200);
  CHECK_CLOSE(sim.forces().energy(), rest, 1e-9*rest);
}

TEST("the virial of the cells is the change of the energy when the box grows")
{
  for (double k : {0.0, 2.0})
  {
    Simulation sim;
    make(sim, 80, 31, 3.7, 1);
    repel(sim, k, 1.3);
    sim.refresh();
    const double virial = sim.mean_stress().trace()*sim.tissue().box().area();
    auto energy = [&](double scale)
    {
      std::vector<Vec> seeds;
      for (FH fh : sim.tissue().faces())
        seeds.push_back(scale*fh->data().centre);
      const double lx = scale*sim.tissue().box().lx(), ly = scale*sim.tissue().box().ly();
      const Tessellation v = voronoi(seeds, lx, ly);
      Simulation other;
      other.create(v.points, v.polygons, Box(lx, ly), 1);
      other.set_target(0, 1.0, 3.7);
      repel(other, k, 1.3);
      for (FH fh : other.tissue().faces())
        fh->data().centre = seeds[fh.idx()];
      other.move_centres(true);
      return other.forces().energy();
    };
    CHECK_CLOSE((energy(1.0 + 1e-6) - energy(1.0 - 1e-6))/2e-6, virial, 1e-6*std::fabs(virial) + 1e-7);
  }
}

TEST("cells of centres divide and leave")
{
  Simulation sim;
  make(sim, 60, 6, 3.7);
  CHECK(sim.run(100) == 100);
  CHECK(sim.divide_cells({7, 20}, true));
  CHECK(sim.num_cells() == 62);
  CHECK_VALID(sim);
  CHECK_CLOSE(off(sim), 0.0, 1e-9);
  const Vec at = sim.tissue().face(30)->data().rc;
  CHECK(sim.divide_cell(30, at, Vec(1.0, 0.3)));
  CHECK(sim.num_cells() == 63);
  CHECK(sim.run(300) == 300);
  CHECK(sim.remove_cells({3, 4, 30}));
  CHECK(sim.num_cells() == 63);                        // they shrink first
  CHECK(sim.run(1200) == 1200);
  CHECK(sim.num_cells() == 60);
  CHECK(sim.topology().events().cells_removed == 3);
  CHECK(sim.topology().events().cells_divided == 3);
  CHECK(sim.tissue().face(3)->erased && !sim.tissue().face(5)->erased);
  CHECK_VALID(sim);
  CHECK_CLOSE(off(sim), 0.0, 1e-9);
  CHECK_CLOSE(sim.mean_area(), 1.0, 1e-12);
  std::vector<int> most;
  for (FH fh : sim.tissue().faces())
    if (most.size() < 50)
      most.push_back(fh.idx());
  CHECK(!sim.remove_cells(most));
  CHECK(!sim.message().empty());
}

TEST("what needs vertices of their own is refused")
{
  Simulation sim;
  make(sim, 60, 6);
  const int junction = (*sim.tissue().edges().begin()).idx();
  CHECK(!sim.ablate_junction(junction) && !sim.message().empty());
  CHECK(!sim.ablate_cells({3}) && !sim.message().empty());
  CHECK(!sim.fuse_cells({3, 4}) && !sim.message().empty());
  CHECK(!sim.fuse_across(junction) && !sim.message().empty());
  CHECK(!sim.drive_junction(junction, 0.1) && !sim.message().empty());
  auto refused = [](const std::function<void()>& body)
  {
    try { body(); }
    catch (const std::invalid_argument&) { return true; }
    return false;
  };
  Shear::Settings shear;
  shear.mode = Shear::Mode::Steady;
  CHECK(refused([&] { sim.set_shear(shear); }));
  sim.wet().enabled = true;
  CHECK(sim.run(5) == 0 && !sim.message().empty());
  sim.wet().enabled = false;
  CHECK(sim.run(5) == 5);

  Simulation open;
  open.create_open(TissueSpec(), 1);
  CHECK(refused([&] { open.move_centres(true); }));
  Simulation cut;
  cut.create_periodic(TissueSpec(), 1);
  CHECK(cut.ablate_cells({3}));
  CHECK(refused([&] { cut.move_centres(true); }));
  CHECK(!cut.centre_model().enabled);
  Simulation sheared;
  sheared.create_periodic(TissueSpec(), 1);
  shear.rate = 0.1;
  sheared.set_shear(shear);
  CHECK(sheared.run(20) == 20);
  CHECK(refused([&] { sheared.move_centres(true); }));
  shear.mode = Shear::Mode::Off;
  sheared.set_shear(shear);
  CHECK(refused([&] { sheared.move_centres(true); }));
}

TEST("active stress and myosin also work with centres")
{
  Simulation sim;
  make(sim, 100, 14, 3.8);
  sim.forces().get("nematic").set("zeta", 0, -0.1);
  sim.myosin().m0.set(0, 0.3);
  sim.myosin().feedback = true;
  sim.start_myosin(Myosin::Start::Even);
  push(sim, 0.4, 1.0);
  CHECK(sim.run(2000) == 2000);
  CHECK(sim.topology().events().t1 > 0);
  CHECK(!sim.myosin().unfilled(sim.tissue()));
  CHECK_VALID(sim);
  CHECK_CLOSE(off(sim), 0.0, 1e-9);
}

TEST("two runs of centres from the same seed are the same")
{
  Simulation a, b;
  for (Simulation* sim : {&a, &b})
  {
    make(*sim, 80, 17, 3.9);
    push(*sim, 0.5, 1.0);
    sim->integrator().temperature = 0.001;
  }
  CHECK(a.run(400) == 400);
  for (int k = 0; k < 40; k++)
    CHECK(b.run(10) == 10);
  for (FH fh : a.tissue().faces())
    CHECK((fh->data().centre - b.tissue().face(fh.idx())->data().centre).len() == 0.0);
}
