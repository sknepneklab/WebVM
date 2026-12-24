#include <algorithm>
#include <map>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

namespace
{
  std::vector<int> sides(Simulation& sim)
  {
    std::vector<int> n;
    for (FH fh : sim.tissue().faces())
      n.push_back(fh->nsides);
    return n;
  }

  TissueSpec cells(int n)
  {
    TissueSpec spec;
    spec.cells = n;
    return spec;
  }

  //! Interior cell closest to a point.
  int cell_near(Simulation& sim, Vec r)
  {
    int best = -1;
    double d = 1e300;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell() && !sim.tissue().on_outline(fh) && sim.tissue().box().min_image(fh->data().rc - r).len() < d)
      {
        d = sim.tissue().box().min_image(fh->data().rc - r).len();
        best = fh.idx();
      }
    return best;
  }
}

TEST("a flip takes one side from two cells and gives one to two others")
{
  Simulation sim;
  sim.create_periodic(cells(100), 1);
  Tissue& t = sim.tissue();
  int done = 0;
  for (EH eh : t.edges())
  {
    HE he = eh->he(), hep = he->pair();
    FH lose1 = he->face(), lose2 = hep->face(), gain1 = he->prev()->pair()->face(), gain2 = he->next()->pair()->face();
    const int n[4] = {lose1->nsides, lose2->nsides, gain1->nsides, gain2->nsides};
    const Vec mid = t.edge_midpoint(eh), along = he->data().l;
    if (t.T1(eh, 0.05) != T1Result::Done)
      continue;
    done++;
    CHECK(lose1->nsides == n[0] - 1 && lose2->nsides == n[1] - 1);
    CHECK(gain1->nsides == n[2] + 1 && gain2->nsides == n[3] + 1);
    CHECK((he->face() == gain1 && hep->face() == gain2) || (he->face() == gain2 && hep->face() == gain1));
    CHECK_CLOSE(he->data().len, 0.05, 1e-12);
    CHECK_CLOSE(dot(he->data().l, along), 0.0, 1e-12);
    CHECK(t.box().min_image(t.edge_midpoint(eh) - mid).len() < 1e-12);
    CHECK_VALID(sim);
    if (done == 60)
      break;
  }
  CHECK(done == 60);
}

TEST("two flips of the same junction restore the contacts")
{
  Simulation sim;
  sim.create_periodic(cells(100), 1);
  const std::vector<int> before = sides(sim);
  for (EH eh : sim.tissue().edges())
    if (sim.tissue().T1(eh, 0.05) == T1Result::Done)
      CHECK(sim.tissue().T1(eh, 0.05) == T1Result::Done);
  CHECK(sides(sim) == before);
  CHECK_VALID(sim);
}

TEST("junctions that touch the outline never flip")
{
  Simulation sim;
  sim.create_open(cells(60), 2);
  Tissue& t = sim.tissue();
  int refused = 0;
  for (EH eh : t.edges())
    if (t.on_outline(eh->he()->from()) || t.on_outline(eh->he()->to()))
    {
      CHECK(t.T1(eh, 0.05) == T1Result::Outline);
      refused++;
    }
  CHECK(refused > 30);
  CHECK_VALID(sim);
}

TEST("the mesh survives a long random sequence of flips, cuts and fusions")
{
  for (bool periodic : {true, false})
    for (std::uint32_t seed = 1; seed <= 6; seed++)
    {
      Simulation sim;
      if (periodic)
        sim.create_periodic(cells(200), seed);
      else
        sim.create_open(cells(200), seed);
      RNG rng(seed);
      Tissue& t = sim.tissue();
      int flips = 0, cuts = 0, fusions = 0;
      for (int k = 0; k < 3000; k++)
      {
        EH eh = t.edge(rng.lrnd(600));
        if (!eh.valid() || eh->erased)
          continue;
        const double what = rng.drnd();
        if (what < 0.97)
          flips += t.T1(eh, 0.05) == T1Result::Done;
        else if (what < 0.985)
          cuts += sim.ablate_junction(eh.idx());
        else
          fusions += sim.fuse_across(eh.idx());
        const std::string error = t.check();
        if (!error.empty())
        {
          check::report(false, "mesh is valid", __FILE__, __LINE__, error);
          break;
        }
        for (FH fh : t.faces())
          if (!t.on_outline(fh) && t.corners(fh) < 3)
            check::report(false, "every inner face keeps three corners", __FILE__, __LINE__);
      }
      CHECK(flips > 500 && cuts > 3 && fusions > 3);
    }
}

TEST("ablating a junction leaves one wound in place of two cells")
{
  Simulation sim;
  sim.create_periodic(cells(100), 1);
  EH eh = sim.tissue().edge(17);
  const double area = eh->he()->face()->data().area + eh->he()->pair()->face()->data().area;
  CHECK(sim.ablate_junction(17));
  CHECK(sim.num_cells() == 98);
  CHECK(sim.num_wounds() == 1);
  CHECK(sim.topology().events().cells_ablated == 2);
  for (FH fh : sim.tissue().faces())
    if (fh->is_wound())
      CHECK_CLOSE(fh->data().area, area, 1e-10);
  CHECK(!sim.ablate_junction(17));
  CHECK(!sim.message().empty());
  CHECK_VALID(sim);
}

TEST("cuts next to a wound make it larger instead of making a second one")
{
  Simulation sim;
  sim.create_periodic(cells(100), 1);
  CHECK(sim.ablate_cells({cell_near(sim, Vec(0, 0))}));
  FH wound;
  for (FH fh : sim.tissue().faces())
    if (fh->is_wound())
      wound = fh;
  const std::uint32_t uid = wound->uid;
  const int next = wound->he()->pair()->face().idx();
  CHECK(sim.ablate_cells({next}));
  CHECK(sim.num_wounds() == 1);
  CHECK(sim.num_cells() == 98);
  for (FH fh : sim.tissue().faces())
    if (fh->is_wound())
      CHECK(fh->uid == uid);
  CHECK_VALID(sim);
}

TEST("cuts that would break the tissue are refused and change nothing")
{
  Simulation sim;
  sim.create_periodic(cells(100), 1);
  Tissue& t = sim.tissue();
  // A ring of cells around one that would be cut loose.
  std::vector<int> ring;
  for (HE he : t.around(t.face(20)))
    ring.push_back(he->pair()->face().idx());
  CHECK(!sim.ablate_cells(ring));
  CHECK(!sim.message().empty());
  // A band right across the periodic box.
  std::vector<int> band, all;
  for (FH fh : t.faces())
  {
    all.push_back(fh.idx());
    if (std::fabs(fh->data().rc.y) < 1.0)
      band.push_back(fh.idx());
  }
  CHECK(!sim.ablate_cells(band));
  CHECK(!sim.ablate_cells(all));
  CHECK(!sim.ablate_cells({}));
  CHECK(!sim.ablate_cells({9999}));
  CHECK(sim.num_cells() == 100 && sim.num_wounds() == 0);
  CHECK_VALID(sim);

  // Two cells far apart make two wounds.
  CHECK(sim.ablate_cells({cell_near(sim, Vec(-3, -3)), cell_near(sim, Vec(3, 3))}));
  CHECK(sim.num_cells() == 98 && sim.num_wounds() == 2);
  CHECK_VALID(sim);
}

TEST("fused cells keep the sum of preferred areas, also when the target changes")
{
  Simulation sim;
  sim.create_periodic(cells(100), 1);
  sim.set_target(0, 1.1, 3.8);
  HE he = sim.tissue().edge(30)->he();
  FH cell = he->face();
  const double len = he->data().len;
  CHECK(sim.fuse_across(30));
  CHECK(sim.num_cells() == 99 && sim.num_wounds() == 0);
  CHECK_CLOSE(cell->data().A0, 2.2, 1e-12);
  CHECK_CLOSE(cell->data().P0, 2*3.8*std::sqrt(1.1) - 2*len, 1e-12);
  sim.set_target(0, 1.0, 3.5);
  CHECK_CLOSE(cell->data().A0, 2.0, 1e-12);
  CHECK_CLOSE(cell->data().P0, 2*3.5 - 2*len, 1e-12);
  CHECK_VALID(sim);
}

namespace
{
  struct WoundRun
  {
    bool periodic;
    int size;               // cells removed
    double A0, p0, purse;
  };

  //! Cut out the cells nearest to the centre and run until the wound has closed, with the mesh checked throughout.
  bool closes(const WoundRun& w, std::uint32_t seed, int max_steps)
  {
    Simulation sim;
    if (w.periodic)
      sim.create_periodic(cells(200), seed);
    else
      sim.create_open(cells(200), seed);
    sim.set_target(0, w.A0, w.p0);
    sim.forces().get("margin").set("wound", 0, w.purse);
    std::vector<std::pair<double, int>> order;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell())
        order.emplace_back(fh->data().rc.len(), fh.idx());
    std::sort(order.begin(), order.end());
    std::vector<int> cut;
    for (int k = 0; k < w.size; k++)
      cut.push_back(order[k].second);
    CHECK(sim.ablate_cells(cut));
    for (int done = 0; done < max_steps && sim.num_wounds() > 0; done += 20)
    {
      if (sim.run(20) < 20)
      {
        check::report(false, "the run is not interrupted", __FILE__, __LINE__, sim.message() + " seed " + std::to_string(seed));
        return false;
      }
      CHECK_VALID(sim);
    }
    CHECK(sim.num_cells() == 200 - w.size);
    CHECK(sim.num_folded() == 0);
    CHECK(sim.topology().events().wounds_closed == 1 - sim.num_wounds());
    return sim.num_wounds() == 0;
  }

  void expect(const WoundRun& w, bool close, int max_steps)
  {
    int closed = 0;
    for (std::uint32_t seed = 1; seed <= 6; seed++)
      closed += closes(w, seed, max_steps);
    check::report(closed == (close ? 6 : 0), close ? "all wounds close" : "no wound closes", __FILE__, __LINE__,
                  std::to_string(closed) + " of 6 closed, size " + std::to_string(w.size));
  }
}

TEST("a crowded tissue closes a small wound without any extra tension")
{
  expect({true, 1, 1.15, 3.8, 0.0}, true, 40000);
  expect({true, 3, 1.15, 3.8, 0.0}, true, 40000);
}

TEST("a crowded tissue closes a large wound without any extra tension")
{
  expect({true, 12, 1.2, 3.8, 0.0}, true, 40000);
}

TEST("a purse string closes small wounds in an open tissue")
{
  expect({false, 1, 1.0, 3.7, 0.5}, true, 40000);
  expect({false, 3, 1.0, 3.7, 0.5}, true, 40000);
}

TEST("a purse string closes large wounds in an open tissue")
{
  expect({false, 8, 1.0, 3.7, 0.5}, true, 40000);
  expect({false, 20, 1.0, 3.7, 0.5}, true, 40000);
}

TEST("a wound in a tense, clamped tissue gapes instead of closing")
{
  expect({true, 3, 1.0, 3.5, 0.0}, false, 10000);
}

TEST("a junction pushed through a T1 shrinks steadily, flips and is let go")
{
  for (double p0 : {3.5, 3.9})
  {
    Simulation sim;
    TissueSpec spec = cells(64);
    spec.lattice = Lattice::Hexagonal;
    sim.create_periodic(spec, 1);
    sim.set_target(0, 1.0, p0);
    const int id = 40;
    HE he = sim.tissue().edge(id)->he();
    const double full = he->data().len;
    const FH lose1 = he->face(), lose2 = he->pair()->face(), gain1 = he->prev()->pair()->face(), gain2 = he->next()->pair()->face();
    CHECK(sim.drive_junction(id, 0.1));
    CHECK(sim.run(100) == 100);
    CHECK_CLOSE(sim.driver().progress(sim.tissue()), -(full - 0.1), 1e-3);
    const double shrunk = sim.forces().energy();
    int k = 0;
    while (sim.driver().active() && k++ < 200)
      CHECK(sim.run(20) == 20);
    CHECK(sim.driver().phase() == JunctionDriver::Phase::Done);
    CHECK(sim.driver().progress(sim.tissue()) > 2.0*sim.topology().min_length);
    CHECK(shrunk > 0.0);
    CHECK(!sim.tissue().share_edge(lose1, lose2));
    CHECK(sim.tissue().share_edge(gain1, gain2));
    CHECK(sim.topology().events().t1 >= 1);
    CHECK_VALID(sim);
  }
}

TEST("a junction is only pushed if it may flip, and cutting it lets go of it")
{
  Simulation sim;
  sim.create_open(cells(60), 2);
  int refused = 0, taken = -1;
  for (EH eh : sim.tissue().edges())
    if (sim.tissue().can_T1(eh) != T1Result::Done)
    {
      CHECK(!sim.drive_junction(eh.idx(), 0.1));
      CHECK(!sim.message().empty());
      refused++;
    }
    else
      taken = eh.idx();
  CHECK(refused > 30);
  CHECK(!sim.drive_junction(100000, 0.1));
  CHECK(sim.drive_junction(taken, 0.1));
  CHECK(sim.run(50) == 50);
  CHECK(sim.ablate_junction(taken) || sim.fuse_across(taken));
  CHECK(sim.run(50) == 50);
  CHECK(sim.driver().phase() == JunctionDriver::Phase::Failed);
  CHECK_VALID(sim);
}
