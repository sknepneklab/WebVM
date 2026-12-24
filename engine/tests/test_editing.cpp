// Changes made by hand: dividing, removing, growing, adding and fusing cells, and cuts at the outline.

#include <algorithm>
#include <numeric>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

namespace
{
  void make(Simulation& sim, bool periodic, int n, std::uint32_t seed, double p0 = 3.7, Lattice lattice = Lattice::Random)
  {
    TissueSpec spec;
    spec.cells = n;
    spec.lattice = lattice;
    if (periodic)
      sim.create_periodic(spec, seed);
    else
      sim.create_open(spec, seed);
    sim.set_target(0, 1.0, p0);
  }

  std::vector<int> all_cells(Simulation& sim)
  {
    std::vector<int> ids;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell())
        ids.push_back(fh.idx());
    return ids;
  }

  //! Ids, nearest to the point first.
  std::vector<int> cells_near(Simulation& sim, const Vec& r)
  {
    std::vector<int> ids = all_cells(sim);
    auto d = [&](int id) { return sim.tissue().box().min_image(sim.tissue().face(id)->data().rc - r).len(); };
    std::sort(ids.begin(), ids.end(), [&](int a, int b) { return d(a) < d(b); });
    return ids;
  }

  double total_area(Simulation& sim) { return sim.mean_area()*sim.num_cells(); }

  bool runs(Simulation& sim, int steps)
  {
    const bool ok = sim.run(steps) == steps;
    check::report(ok, "the run is not interrupted", __FILE__, __LINE__, sim.message());
    return ok;
  }

  std::vector<int> outline_edges(Simulation& sim)
  {
    std::vector<int> ids;
    for (EH eh : sim.tissue().edges())
      if (eh->he()->face()->is_outside() || eh->he()->pair()->face()->is_outside())
        ids.push_back(eh.idx());
    return ids;
  }
}

TEST("every cell can divide, and area, preferred area and shape index are kept")
{
  for (bool periodic : {true, false})
    for (Lattice lattice : {Lattice::Random, Lattice::Hexagonal})
    {
      Simulation sim;
      make(sim, periodic, 120, 2, 3.7, lattice);
      Tissue& t = sim.tissue();
      const double area = total_area(sim);
      const int v = t.num_vertices(), e = t.num_edges(), f = t.num_faces(), n = sim.num_cells();
      int done = 0;
      for (int id : all_cells(sim))
      {
        const double before = t.face(id)->data().area, A0 = t.face(id)->data().A0;
        CHECK(sim.divide_cells({id}));
        done++;
        CHECK(t.num_vertices() == v + 2*done && t.num_edges() == e + 3*done && t.num_faces() == f + done);
        FH a = t.face(id), b;
        for (FH fh : t.faces())
          b = fh;                                    // the new cell is the last one
        CHECK(t.share_edge(a, b));
        CHECK_CLOSE(a->data().area + b->data().area, before, 1e-10);
        CHECK_CLOSE(a->data().A0 + b->data().A0, A0, 1e-12);
        CHECK(a->data().area > 0.25*before && b->data().area > 0.25*before);
        for (FH fh : {a, b})
          CHECK_CLOSE(fh->data().P0/std::sqrt(fh->data().A0), 3.7, 1e-12);
        CHECK_VALID(sim);
      }
      CHECK(sim.num_cells() == 2*n && sim.num_folded() == 0);
      CHECK(sim.topology().events().cells_divided == n);
      CHECK_CLOSE(total_area(sim), area, 1e-9);
      CHECK(runs(sim, 200));
      CHECK_VALID(sim);
      CHECK(sim.num_folded() == 0);
    }
}

TEST("a cell divides across its long axis, or along the line that is given")
{
  Simulation sim;
  // Three bricks. The middle one is long in the x direction.
  sim.create({{0, 0}, {3, 0}, {3, 1}, {0, 1}, {0, 2}, {3, 2}, {0, -1}, {3, -1}}, {{0, 1, 2, 3}, {3, 2, 5, 4}, {6, 7, 1, 0}}, Box(), 1);
  CHECK(sim.divide_cells({0}));
  CHECK_VALID(sim);
  EH fresh;
  for (EH eh : sim.tissue().edges())
    fresh = eh;
  CHECK_CLOSE(fresh->he()->data().l.x, 0.0, 1e-9);
  CHECK_CLOSE(std::fabs(fresh->he()->data().l.y), 1.0, 1e-9);
  CHECK_CLOSE(fresh->he()->from()->r.x, 1.5, 1e-9);

  CHECK(sim.divide_cell(1, Vec(2.0, 1.5), Vec(-2.0, 0.0)));
  CHECK_VALID(sim);
  for (EH eh : sim.tissue().edges())
    fresh = eh;
  CHECK_CLOSE(fresh->he()->data().len, 3.0, 1e-9);
  CHECK_CLOSE(fresh->he()->from()->r.y, 1.5, 1e-9);

  // Lines that miss the cell or cut off next to nothing, and things that are not cells
  const int n = sim.num_cells();
  CHECK(!sim.divide_cell(2, Vec(9.0, 9.0), Vec(1.0, 0.0)));
  CHECK(!sim.message().empty());
  CHECK(!sim.divide_cell(2, Vec(1.0, -0.02), Vec(1.0, 0.0)));
  CHECK(!sim.divide_cells({500}));
  CHECK(!sim.divide_cells({-1}));
  CHECK(!sim.divide_cells({}));
  CHECK(sim.num_cells() == n);
  CHECK_VALID(sim);
}

TEST("daughters can grow to the size of their parent")
{
  Simulation sim;
  make(sim, false, 40, 1);
  sim.growth().rate = 0.5;
  const auto ids = cells_near(sim, Vec());
  CHECK(sim.divide_cells({ids[0], ids[5]}, true));
  CHECK(runs(sim, 400));
  for (FH fh : sim.tissue().faces())
    if (fh->is_cell())
    {
      CHECK_CLOSE(fh->data().A0, 1.0, 1e-12);
      CHECK_CLOSE(fh->data().P0, 3.7, 1e-12);
    }
  CHECK(sim.num_cells() == 42);
}

TEST("cells grow and shrink at the given rate and keep their shape index")
{
  Simulation sim;
  make(sim, false, 60, 1);
  const int id = cells_near(sim, Vec())[0];
  FH fh = sim.tissue().face(id);
  CHECK(sim.resize_cells({id}, 2.0));
  sim.growth().rate = 0.1;
  CHECK(runs(sim, 500));                                // t = 5
  CHECK_CLOSE(fh->data().A0, 1.5, 1e-9);
  CHECK(runs(sim, 6000));
  CHECK_CLOSE(fh->data().A0, 2.0, 1e-12);
  CHECK_CLOSE(fh->data().P0, 3.7*std::sqrt(2.0), 1e-12);
  CHECK_CLOSE(fh->data().area, 2.0, 0.1);
  sim.set_target(0, 1.2, 3.8);                          // new values for the type apply to large cells, too
  CHECK_CLOSE(fh->data().A0, 2.4, 1e-12);
  CHECK_CLOSE(fh->data().P0, 3.8*std::sqrt(2.4), 1e-12);
  CHECK(sim.resize_cells({id}, 0.25));
  CHECK(runs(sim, 2000));
  CHECK_CLOSE(fh->data().A0, 0.6, 1e-9);
  CHECK(!sim.resize_cells({id}, 0.0));
  CHECK(!sim.resize_cells({}, 2.0));
  CHECK(!sim.resize_cells({12345}, 2.0));
}

namespace
{
  //! Remove the cells nearest to the centre and wait until they have gone.
  void remove_centre(bool periodic, double p0, double A0, int how_many, bool flips, std::uint32_t seed)
  {
    Simulation sim;
    make(sim, periodic, 100, seed, p0);
    sim.set_target(0, A0, p0);
    sim.topology().t1_enabled = flips;
    auto ids = cells_near(sim, Vec());
    ids.resize(how_many);
    CHECK(sim.remove_cells(ids));
    CHECK(sim.message().empty());
    int k = 0;
    for (; k < 200 && sim.num_cells() > 100 - how_many; k++)
    {
      if (!runs(sim, 20))
        return;
      CHECK_VALID(sim);
    }
    check::report(sim.num_cells() == 100 - how_many, "all chosen cells have gone", __FILE__, __LINE__,
                  std::to_string(sim.num_cells()) + " left, p0 " + std::to_string(p0) + " seed " + std::to_string(seed));
    CHECK(sim.num_wounds() == 0 && sim.num_folded() == 0);
    CHECK(sim.topology().events().cells_removed == how_many);
    for (int id : ids)
      CHECK(sim.tissue().face(id)->erased);
  }
}

TEST("a removed cell shrinks until its neighbours have closed the gap")
{
  for (bool periodic : {true, false})
    for (double p0 : {3.0, 3.7, 4.0})
      for (double A0 : {0.8, 1.2})
        for (std::uint32_t seed = 1; seed <= 3; seed++)
          remove_centre(periodic, p0, A0, 1, true, seed);
}

TEST("a selection of cells can be removed together")
{
  for (bool periodic : {true, false})
    for (double p0 : {3.4, 3.9})
      for (int how_many : {2, 7, 19})
        remove_centre(periodic, p0, 1.0, how_many, true, 1);
}

TEST("cells can also be removed if junctions do not flip otherwise")
{
  for (std::uint32_t seed = 1; seed <= 4; seed++)
    remove_centre(true, 3.7, 1.0, 1, false, seed);
}

TEST("a periodic tissue can be thinned out, but not emptied")
{
  // At the end the cells are stretched to more than three times their preferred area.
  for (std::uint32_t seed = 1; seed <= 8; seed++)
  {
    Simulation sim;
    make(sim, true, 40, seed, 3.8);
    sim.growth().rate = 0.3;
    sim.integrator().dt = 0.004;                        // the forces get strong
    while (sim.num_cells() > 12)
    {
      const int before = sim.num_cells();
      CHECK(sim.remove_cells({all_cells(sim)[before/2]}));
      for (int k = 0; k < 100 && sim.num_cells() == before; k++)
        if (!runs(sim, 50))
          return;
      CHECK_VALID(sim);
      if (sim.num_cells() != before - 1)
      {
        check::report(false, "the cell has gone", __FILE__, __LINE__, std::to_string(before) + ", seed " + std::to_string(seed));
        return;
      }
    }
    CHECK(sim.num_folded() == 0);
    CHECK(!sim.remove_cells({all_cells(sim)[0]}));
    CHECK(!sim.message().empty());
  }
}

TEST("cells at the edge can be cut away one by one until a single one is left")
{
  for (bool ablate : {true, false})
    for (std::uint32_t seed = 1; seed <= 4; seed++)
    {
      Simulation sim;
      make(sim, false, 60, seed);
      RNG rng(seed);
      int refused = 0;
      while (sim.num_cells() > 1 && refused < 1000)
      {
        std::vector<int> rim;
        for (int id : all_cells(sim))
          if (sim.tissue().on_outline(sim.tissue().face(id)))
            rim.push_back(id);
        const int before = sim.num_cells(), id = rim[rng.lrnd(static_cast<int>(rim.size()) - 1)];
        const bool ok = ablate ? sim.ablate_cells({id}) : sim.remove_cells({id});
        CHECK(sim.num_cells() == before - ok);
        CHECK(sim.num_wounds() == 0);
        CHECK(ok == sim.message().empty());
        CHECK_VALID(sim);
        refused += !ok;
        if (sim.num_cells() > 20 && !runs(sim, 5))
          break;
      }
      CHECK(sim.num_cells() == 1);
      CHECK(!sim.ablate_cells(all_cells(sim)) && !sim.remove_cells(all_cells(sim)));
      CHECK(runs(sim, 100));
    }
}

TEST("a wound next to a cut at the edge opens to the outside")
{
  Simulation sim;
  make(sim, false, 100, 1);
  Tissue& t = sim.tissue();
  // A cell of the second row, and one of its neighbours at the edge
  FH inner, rim;
  for (FH fh : t.faces())
    if (fh->is_cell() && !t.on_outline(fh))
      for (HE he : t.around(fh))
        if (t.on_outline(he->pair()->face()))
        {
          inner = fh;
          rim = he->pair()->face();
        }
  CHECK(sim.ablate_cells({inner.idx()}));
  CHECK(sim.num_wounds() == 1);
  CHECK(sim.ablate_cells({rim.idx()}));
  CHECK(sim.num_wounds() == 0 && sim.num_cells() == 98);
  CHECK_VALID(sim);
  CHECK(runs(sim, 500));
  CHECK_VALID(sim);

  // A cut right through the tissue would leave two pieces.
  std::vector<int> band;
  for (FH fh : t.faces())
    if (fh->is_cell() && std::fabs(fh->data().rc.x) < 1.0)
      band.push_back(fh.idx());
  CHECK(!sim.ablate_cells(band));
  CHECK(!sim.message().empty());
  CHECK(sim.num_cells() == 98);
  CHECK_VALID(sim);
}

TEST("new cells can be attached to the edge of an open tissue")
{
  for (Lattice lattice : {Lattice::Random, Lattice::Hexagonal})
  {
    Simulation sim;
    make(sim, false, 50, 1, 3.7, lattice);
    Tissue& t = sim.tissue();
    const int start = sim.num_cells();
    RNG rng(5);
    int added = 0, refused = 0;
    for (int k = 0; k < 1000 && added < 100; k++)
    {
      const auto edges = outline_edges(sim);
      const int id = edges[rng.lrnd(static_cast<int>(edges.size()) - 1)];
      if (sim.add_cell(id))
      {
        added++;
        FH fresh;
        for (FH fh : t.faces())
          fresh = fh;
        CHECK(fresh->is_cell() && fresh->data().area > 0.4 && fresh->data().area < 2.0);
        CHECK_CLOSE(fresh->data().A0, 1.0, 1e-12);
        CHECK_CLOSE(fresh->data().P0, 3.7, 1e-12);
      }
      else
        refused++;
      CHECK_VALID(sim);
      CHECK(sim.num_folded() == 0);
      if (!runs(sim, 20))
        break;
    }
    check::report(added == 100, "cells are added", __FILE__, __LINE__, std::to_string(added) + ", refused " + std::to_string(refused));
    CHECK(sim.num_cells() == start + added);
    for (EH eh : t.edges())
      if (!eh->he()->face()->is_outside() && !eh->he()->pair()->face()->is_outside())
      {
        CHECK(!sim.add_cell(eh.idx()));
        break;
      }
  }
}

TEST("several cells fuse if they form one patch")
{
  Simulation sim;
  make(sim, true, 100, 1);
  const auto ids = cells_near(sim, Vec());
  const double len_before = sim.tissue().face(ids[0])->data().perim;
  CHECK(len_before > 0.0);
  CHECK(!sim.fuse_cells({ids[0]}));
  CHECK(!sim.fuse_cells({ids[0], ids[99]}));
  double perimeters = 0.0;
  std::vector<int> three(ids.begin(), ids.begin() + 3);
  for (int id : three)
    perimeters += sim.tissue().face(id)->data().perim;
  CHECK(sim.fuse_cells(three));
  FH cell = sim.tissue().face(ids[0]);
  CHECK(sim.num_cells() == 98);
  CHECK_CLOSE(cell->data().A0, 3.0, 1e-12);
  CHECK_CLOSE(cell->data().P0, 3*3.7 - (perimeters - cell->data().perim), 1e-9);
  CHECK(sim.divide_cells({ids[0]}));                    // and the result is a normal cell again
  CHECK_CLOSE(cell->data().P0, 3.7*std::sqrt(cell->data().A0), 1e-9);
  CHECK_VALID(sim);
}

namespace
{
  //! Everything at once, at random, while the tissue moves.
  void edit_at_random(bool periodic, double p0, std::uint32_t seed)
  {
    Simulation sim;
    make(sim, periodic, 100, seed, p0);
    sim.integrator().temperature = 0.002;
    sim.forces().get("margin").set("wound", 0, 0.3);
    sim.growth().rate = 0.3;
    RNG rng(100 + seed);
    int folded = 0, done = 0;
    for (int k = 0; k < 250; k++)
    {
      auto ids = all_cells(sim);
      const int n = static_cast<int>(ids.size()), id = ids[rng.lrnd(n - 1)];
      std::vector<int> some{id};
      if (rng.drnd() < 0.3)
        some = std::vector<int>(1, id), some.push_back(ids[rng.lrnd(n - 1)]);
      const double angle = 2*M_PI*rng.drnd();
      const int edge = rng.lrnd(3*n);
      const int what = n > 130 ? 1 : (n < 70 ? 0 : rng.lrnd(8));
      switch (what)
      {
        case 0: case 7: done += sim.divide_cells(some, true); break;
        case 1: case 8: done += sim.remove_cells(some); break;
        case 2: done += sim.divide_cell(id, sim.tissue().face(id)->data().rc, Vec(std::cos(angle), std::sin(angle)), true); break;
        case 3: done += sim.ablate_cells(some); break;
        case 4: done += sim.fuse_across(edge) && sim.divide_cells({id}, false); break;
        case 5: done += sim.resize_cells(some, rng.drnd() < 0.5 ? 0.7 : 1.4); break;
        case 6: done += periodic ? sim.ablate_junction(edge) : sim.add_cell(outline_edges(sim)[rng.lrnd(9)]); break;
      }
      const std::string error = sim.tissue().check();
      if (!error.empty())
      {
        check::report(false, "mesh is valid", __FILE__, __LINE__, error + " after " + std::to_string(what));
        return;
      }
      if (sim.run(20) < 20)
      {
        check::report(false, "the run is not interrupted", __FILE__, __LINE__,
                      sim.message() + " after " + std::to_string(what) + ", seed " + std::to_string(seed) + ", k " + std::to_string(k));
        return;
      }
      CHECK_VALID(sim);
      folded += sim.num_folded() > 0;
    }
    CHECK(done > 150);
    check::report(folded <= 5, "nothing stays folded", __FILE__, __LINE__, std::to_string(folded));
  }
}

TEST("a tense periodic tissue survives random editing") { for (int s = 1; s <= 6; s++) edit_at_random(true, 3.4, s); }
TEST("a soft periodic tissue survives random editing") { for (int s = 1; s <= 6; s++) edit_at_random(true, 3.85, s); }
TEST("a tense open tissue survives random editing") { for (int s = 1; s <= 6; s++) edit_at_random(false, 3.4, s); }
TEST("a soft open tissue survives random editing") { for (int s = 1; s <= 6; s++) edit_at_random(false, 3.85, s); }
