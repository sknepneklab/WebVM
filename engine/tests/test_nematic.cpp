// Active stress and myosin: against theory, and in tissues whose connectivity changes.

#include <algorithm>
#include <map>
#include <numeric>
#include <set>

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

  std::vector<int> all_cells(Simulation& sim)
  {
    std::vector<int> ids;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell())
        ids.push_back(fh.idx());
    return ids;
  }

  void activate(Simulation& sim, double zeta, bool length, bool myosin)
  {
    Force& f = sim.forces().get("nematic");
    f.set("zeta", 0, 0.0);
    f.set("zeta", 1, zeta);
    f.set("length", 0, length);
    f.set("myosin", 0, myosin);
    sim.myosin().m0.set(0, 0.0);
    sim.myosin().m0.set(1, 1.0);
  }

  bool runs(Simulation& sim, int steps)
  {
    const bool ok = sim.run(steps) == steps;
    check::report(ok, "the run is not interrupted", __FILE__, __LINE__, sim.message());
    return ok;
  }

  double cos2(const Vec& a, const Vec& b) { return dot(a, b)*dot(a, b); }

  //! A crescent of cells that contract along their myosin, in a disc whose outline is held.
  void make_streak(Simulation& sim, int cells, std::uint32_t seed)
  {
    make(sim, false, cells, seed);
    sim.set_target(0, 1.0, 3.9);
    sim.forces().get("perimeter").set("k", 0, 0.036);
    activate(sim, -1.0, false, true);
    sim.set_type(cells_in(sim.tissue(), Crescent()), 1);
    sim.start_myosin(Myosin::Start::AlongX);
    sim.hold_outline(true);
    sim.integrator().dt = 0.05;
  }
}

TEST("the axis of a cell follows from its shape or its myosin")
{
  // Three bricks side by side, twice as wide as they are high, with twofold vertices only at the outline
  Simulation sim;
  sim.create({{0, 0}, {2, 0}, {4, 0}, {6, 0}, {6, 1}, {4, 1}, {2, 1}, {0, 1}}, {{0, 1, 6, 7}, {1, 2, 5, 6}, {2, 3, 4, 5}}, Box(), 1);
  activate(sim, -0.5, true, false);
  sim.refresh();
  for (FH fh : sim.tissue().faces())
    if (fh->is_cell())
    {
      const SymTensor q = fh->data().Q;                // (4 xx + 2 yy)/6 - 1/2
      CHECK_CLOSE(q.xx, 1.0/6, 1e-14);
      CHECK_CLOSE(q.yy, -1.0/6, 1e-14);
      CHECK_CLOSE(q.xy, 0.0, 1e-14);
    }

  // Myosin on the vertical sides only turns the axis round.
  activate(sim, -0.5, false, true);
  FH cell = sim.tissue().face(1);
  sim.set_type({1}, 1);
  for (HE he : sim.tissue().around(cell))
    he->data().myo = std::fabs(he->data().l.y) > 0.5 ? 0.8 : 0.0;
  sim.refresh();
  CHECK_CLOSE(cell->data().Q.xx, -0.5, 1e-14);
  CHECK_CLOSE(cell->data().Q.yy, 0.5, 1e-14);
  // Without any myosin there is no active stress, not even a pressure.
  for (HE he : sim.tissue().around(cell))
    he->data().myo = 0.0;
  sim.refresh();
  CHECK_CLOSE(cell->data().Q.xx, 0.0, 1e-14);
  CHECK_CLOSE(cell->data().Q.yy, 0.0, 1e-14);

  // A regular hexagon has no axis.
  make(sim, true, 100, 1, Lattice::Hexagonal);
  activate(sim, -0.5, true, false);
  sim.refresh();
  for (FH fh : sim.tissue().faces())
    CHECK(std::hypot(fh->data().Q.xx, fh->data().Q.xy) < 1e-12);
}

TEST("the forces of the active stress do the work of the active stress")
{
  // Under a uniform deformation with rate L the vertices move with L r, and the power of the forces is minus
  // the sum of area times stress times L over all cells. This fixes the sign, the size and the geometry of the forces.
  Simulation sim;
  make(sim, false, 150, 3);
  std::vector<int> some;
  for (int id : all_cells(sim))
    if (id % 3)
      some.push_back(id);
  sim.set_type(some, 1);
  for (const auto& weight : {std::make_pair(true, false), std::make_pair(false, true), std::make_pair(true, true)})
  {
    activate(sim, 0.0, weight.first, weight.second);
    sim.start_myosin(Myosin::Start::AlongX);
    std::map<int, Vec> passive;
    for (VH vh : sim.tissue().vertices())
      passive[vh.idx()] = vh->data().force;
    activate(sim, 0.7, weight.first, weight.second);
    sim.refresh();
    Vec total;
    double size = 0.0;
    for (VH vh : sim.tissue().vertices())
    {
      total += vh->data().force - passive[vh.idx()];
      size = std::max(size, (vh->data().force - passive[vh.idx()]).len());
    }
    CHECK(size > 0.01);
    CHECK(total.len() < 1e-12);                        // no net force
    for (const auto& L : {std::vector<double>{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}})
    {
      double power = 0.0, expected = 0.0;
      for (VH vh : sim.tissue().vertices())
      {
        const Vec v(L[0]*vh->r.x + L[1]*vh->r.y, L[2]*vh->r.x + L[3]*vh->r.y);
        power += dot(vh->data().force - passive[vh.idx()], v);
      }
      for (FH fh : sim.tissue().faces())
        if (fh->is_cell() && fh->data().type == 1)
          expected -= fh->data().area*(-0.7)*(fh->data().Q.xx*L[0] + fh->data().Q.xy*(L[1] + L[2]) + fh->data().Q.yy*L[3]);
      CHECK_CLOSE(power, expected, 1e-11);
    }
  }
}

TEST("contractile cells shorten along their axis, extensile cells lengthen")
{
  for (double zeta : {-0.4, 0.4})
  {
    Simulation sim;
    make(sim, false, 200, 5);
    sim.set_type(all_cells(sim), 1);
    activate(sim, zeta, false, true);
    sim.myosin().feedback = false;
    sim.start_myosin(Myosin::Start::AlongX);
    auto widths = [&]
    {
      double xx = 0.0, yy = 0.0;
      for (FH fh : sim.tissue().faces())
        if (fh->is_cell())
        {
          xx += fh->data().rc.x*fh->data().rc.x;
          yy += fh->data().rc.y*fh->data().rc.y;
        }
      return std::sqrt(xx/yy);
    };
    const double before = widths();
    if (!runs(sim, 3000))
      return;
    CHECK(zeta < 0 ? widths() < 0.93*before : widths() > 1.07*before);
    CHECK_VALID(sim);
  }
}

TEST("myosin relaxes towards the sides along the principal stress")
{
  // A honeycomb in a box that is too long: tension along x everywhere. High friction keeps it in place.
  Simulation sim;
  make(sim, true, 100, 1, Lattice::Hexagonal);
  for (VH vh : sim.tissue().vertices())
    vh->r = Vec(1.04*vh->r.x, vh->r.y);                // small enough to stay within the box
  sim.set_type(all_cells(sim), 1);
  activate(sim, 0.0, false, true);
  sim.refresh();
  sim.integrator().friction = 1e12;
  sim.integrator().dt = 0.1;
  sim.myosin().tau = 5.0;
  Vec axis = sim.tissue().face(44)->data().stress.axis();
  for (int power : {2, 4})
  {
    sim.myosin().power = power;
    sim.start_myosin(Myosin::Start::Even);
    if (!runs(sim, 70))
      return;
    FH fh = sim.tissue().face(44);
    for (HE he : sim.tissue().around(fh))
    {
      double target = cos2(he->data().direction(), axis);
      target = power == 4 ? target*target : target;
      CHECK_CLOSE(he->data().myo, target + (0.5 - target)*std::pow(1.0 - 0.1/5.0, 70), 1e-9);
    }
  }
  // Without the feedback it stays as it is.
  sim.myosin().feedback = false;
  sim.start_myosin(Myosin::Start::Even);
  runs(sim, 20);
  for (HE he : sim.tissue().around(FH(sim.tissue().face(44))))
    CHECK(he->data().myo == 0.5);
}

TEST("the stress is averaged over shells of cells of the same type")
{
  Simulation sim;
  make(sim, false, 120, 8);
  std::vector<int> some;
  for (int id : all_cells(sim))
    if (id % 4)
      some.push_back(id);
  sim.set_type(some, 1);
  activate(sim, 0.0, false, true);
  sim.myosin().tau = 0.0;                              // follows at once
  sim.ablate_cells({some[5]});
  Tissue& t = sim.tissue();
  for (int shells : {0, 1, 2, 5})
  {
    // Stresses made up for the purpose
    for (FH fh : t.faces())
      fh->data().stress = SymTensor{std::sin(3.0*fh.idx()), std::cos(7.0*fh.idx()), std::sin(5.0*fh.idx())};
    sim.myosin().shells = shells;
    sim.myosin().step(t, 0.1, sim.topology().version());
    int checked = 0;
    for (FH fh : t.faces())
    {
      if (!fh->is_cell())
        continue;
      std::set<int> near{fh.idx()};
      for (int s = 0; s < shells; s++)
      {
        std::set<int> wider = near;
        for (int id : near)
          for (HE he : t.around(t.face(id)))
            if (he->pair()->face()->is_cell())
              wider.insert(he->pair()->face().idx());
        near = wider;
      }
      SymTensor mean;
      for (int id : near)
        if (t.face(id)->data().type == 1)
          mean += t.face(id)->data().stress;
      for (HE he : t.around(fh))
      {
        CHECK_CLOSE(he->data().myo, fh->data().type == 1 ? cos2(he->data().direction(), mean.axis()) : 0.0, 1e-9);
        checked++;
      }
    }
    CHECK(checked > 500);
  }
}

TEST("new sides get myosin from the stress of their own cell")
{
  Simulation sim;
  make(sim, true, 100, 4);
  sim.set_type(all_cells(sim), 1);
  activate(sim, 0.0, false, true);
  sim.myosin().feedback = false;
  sim.start_myosin(Myosin::Start::Even);
  Tissue& t = sim.tissue();
  // A flip: only the two sides of this junction change.
  int flipped = -1;
  for (EH eh : t.edges())
    if (flipped < 0 && sim.topology().flip_junction(eh.idx()) == T1Result::Done)
      flipped = eh.idx();
  CHECK(sim.myosin().unfilled(t));
  sim.refresh();
  CHECK(!sim.myosin().unfilled(t));
  int even = 0, fresh = 0;
  for (EH eh : t.edges())
    for (HE he : {eh->he(), eh->he()->pair()})
      if (eh.idx() == flipped)
      {
        // Filling looked at the stress before the active part changed, but here zeta = 0.
        CHECK_CLOSE(he->data().myo, cos2(he->data().direction(), he->face()->data().stress.axis()), 1e-9);
        fresh++;
      }
      else
        even += he->data().myo == 0.5;
  CHECK(fresh == 2 && even == 2*t.num_edges() - 2);

  // A division: the cut sides keep their value, the new junction gets one.
  CHECK(sim.divide_cells({17}));
  CHECK(!sim.myosin().unfilled(t));
  CHECK(t.num_faces() == 101);
  for (FH fh : t.faces())
    CHECK(fh->data().type == 1);
}

TEST("only cells of the right type have myosin, also after their type changes")
{
  Simulation sim;
  make(sim, false, 150, 6);
  const std::vector<int> crescent = cells_in(sim.tissue(), Crescent());
  activate(sim, -0.3, false, true);
  sim.set_type(crescent, 1);
  auto sum = [&](int id)
  {
    double m = 0.0;
    for (HE he : sim.tissue().around(FH(sim.tissue().face(id))))
      m += he->data().myo;
    return m;
  };
  for (int id : all_cells(sim))
    CHECK((sum(id) > 0.0) == (sim.tissue().face(id)->data().type == 1));
  const int changing = crescent[2];
  sim.set_type({changing}, 0);
  CHECK(sum(changing) == 0.0);
  runs(sim, 50);
  CHECK(sum(changing) == 0.0);
  sim.set_type({changing}, 1);
  CHECK(sum(changing) > 0.0);

  // Target values of type 0 hold for all types, unless a type has its own.
  sim.set_target(0, 1.3, 3.5);
  CHECK_CLOSE(sim.tissue().face(changing)->data().A0, 1.3, 1e-14);
  sim.set_target(1, 0.8, 3.6);
  CHECK_CLOSE(sim.tissue().face(changing)->data().A0, 0.8, 1e-14);
  CHECK_CLOSE(sim.tissue().face(changing)->data().P0, 3.6*std::sqrt(0.8), 1e-14);
  sim.set_target(0, 1.1, 3.5);
  CHECK_CLOSE(sim.tissue().face(changing)->data().A0, 0.8, 1e-14);
}

TEST("the crescent lies where its two circles say")
{
  for (int cells : {200, 2000})
  {
    Simulation sim;
    make(sim, false, cells, 2);
    const auto ids = cells_in(sim.tissue(), Crescent());
    double area = 0.0;
    Vec centre;
    for (int id : ids)
    {
      const Vec r = sim.tissue().face(id)->data().rc;
      area += sim.tissue().face(id)->data().area;
      centre += (1.0/ids.size())*r;
      CHECK(!sim.tissue().on_outline(sim.tissue().face(id)));
    }
    // Area between the circles: that of the first one less the lens they share.
    const double a = 0.75, b = 0.9, d = 0.3375, R2 = cells/M_PI;
    const double x = (d*d + a*a - b*b)/(2*d), lens = a*a*std::acos(x/a) + b*b*std::acos((d - x)/b) - std::sqrt((a*a - x*x))*d;
    const double expected = (M_PI*a*a - lens)*R2;
    CHECK_CLOSE(area, expected, cells == 200 ? 0.15*expected : 0.05*expected);
    CHECK(centre.y < -0.3*std::sqrt(R2) && std::fabs(centre.x) < 0.1*std::sqrt(R2));
  }
}

TEST("an outline that is held does not move, whatever happens inside")
{
  Simulation sim;
  make_streak(sim, 300, 1);
  Tissue& t = sim.tissue();
  std::map<int, Vec> held;
  for (VH vh : t.vertices())
    if (vh->fixed)
      held[vh.idx()] = vh->r;
  CHECK(held.size() > 50);
  const double area = sim.mean_area()*sim.num_cells();
  if (!runs(sim, 2000))
    return;
  for (const auto& [id, r] : held)
    CHECK((t.vertex(id)->r - r).len() == 0.0);
  CHECK_CLOSE(sim.mean_area()*sim.num_cells(), area, 1e-9);
  CHECK(sim.topology().events().t1 > 0);

  // A cell at the edge divides: a new vertex on the outline is held as well.
  int divided = 0;
  for (int id : all_cells(sim))
    if (divided < 5 && t.on_outline(t.face(id)) && sim.divide_cells({id}))
      divided++;
  CHECK(divided == 5);
  for (VH vh : t.vertices())
    CHECK(vh->fixed == t.on_outline(vh));
  // Where cells are cut away, the new outline is free. Where a cell is added, what it covers is let go.
  std::vector<int> edge;
  for (int id : all_cells(sim))
    if (t.on_outline(t.face(id)))
      edge.push_back(id);
  CHECK(sim.ablate_cells({edge[3]}));
  int free_ones = 0;
  for (VH vh : t.vertices())
  {
    CHECK(!vh->fixed || t.on_outline(vh));
    free_ones += !vh->fixed && t.on_outline(vh);
  }
  CHECK(free_ones > 0);
  for (EH eh : t.edges())
    if ((eh->he()->face()->is_outside() || eh->he()->pair()->face()->is_outside()) && sim.add_cell(eh.idx()))
      break;
  CHECK(sim.topology().events().cells_added == 1);
  for (VH vh : t.vertices())
    CHECK(!vh->fixed || t.on_outline(vh));
  runs(sim, 300);
  CHECK_VALID(sim);
  sim.hold_outline(false);
  for (VH vh : t.vertices())
    CHECK(!vh->fixed);
}

TEST("a crescent of active cells narrows along its myosin and stretches across it")
{
  int formed = 0;
  double all_total = 0.0, all_parts = 0.0;
  for (std::uint32_t seed : {1, 2, 3})
  {
    Simulation sim;
    make_streak(sim, 500, seed);
    auto shape = [&](double& width, double& height)
    {
      double n = 0.0, xx = 0.0, yy = 0.0;
      Vec mean;
      for (int pass = 0; pass < 2; pass++)
        for (FH fh : sim.tissue().faces())
          if (fh->is_cell() && fh->data().type == 1)
          {
            const Vec r = fh->data().rc;
            if (pass == 0)
            {
              n += 1.0;
              mean += r;
              continue;
            }
            xx += (r.x - mean.x/n)*(r.x - mean.x/n)/n;
            yy += (r.y - mean.y/n)*(r.y - mean.y/n)/n;
          }
      width = std::sqrt(xx);
      height = std::sqrt(yy);
    };
    double w0, h0, w1, h1;
    shape(w0, h0);
    if (!runs(sim, 10000))
      return;
    shape(w1, h1);
    formed += w1/h1 < 0.6*w0/h0;
    // The tissue changes shape by rearranging or by stretching its cells, and nothing else.
    const auto& h = sim.graner().active();
    const double total = h.total.yy - h.total.xx, parts = h.rearranged.yy - h.rearranged.xx + h.strain.yy - h.strain.xx;
    CHECK(total > 0.2);
    CHECK_CLOSE(parts, total, 0.3*total);
    all_total += total;
    all_parts += parts;
    CHECK(sim.num_folded() == 0);
    CHECK_VALID(sim);
  }
  CHECK(formed == 3);
  CHECK_CLOSE(all_parts, all_total, 0.15*all_total);
}

TEST("runs with active stress and myosin repeat exactly, in one piece or in many")
{
  auto finish = [](int pieces)
  {
    Simulation sim;
    make_streak(sim, 200, 5);
    for (int k = 0; k < pieces; k++)
      sim.run(1200/pieces);
    std::vector<double> state;
    for (VH vh : sim.tissue().vertices())
    {
      state.push_back(vh->r.x);
      state.push_back(vh->r.y);
    }
    for (EH eh : sim.tissue().edges())
      state.push_back(eh->he()->data().myo);
    state.push_back(sim.graner().active().total.yy);
    for (FH fh : sim.tissue().faces())
      state.push_back(sim.flow().velocity(fh).y);
    return state;
  };
  const auto once = finish(1);
  CHECK(once == finish(1));
  CHECK(once == finish(120));
}

namespace
{
  //! Everything at once: active cells, held or free outline, and changes made by hand.
  void edit_active(bool periodic, bool length, bool myosin, double zeta, std::uint32_t seed)
  {
    Simulation sim;
    make(sim, periodic, 150, seed);
    sim.set_target(0, 1.0, 3.8);
    sim.forces().get("perimeter").set("k", 0, 0.1);
    activate(sim, zeta, length, myosin);
    RNG rng(seed + 100);
    auto pick = [&] { const auto ids = all_cells(sim); return ids[static_cast<int>(rng.drnd()*ids.size())]; };
    for (int k = 0; k < 60; k++)
      sim.set_type({pick()}, 1);
    sim.start_myosin(Myosin::Start::Even);
    sim.hold_outline(!periodic && seed % 2);
    sim.integrator().dt = 0.02;
    for (int k = 0; k < 60; k++)
    {
      const int id = pick();
      switch (static_cast<int>(rng.drnd()*7))
      {
        case 0: sim.ablate_cells({id}); break;
        case 1: sim.divide_cells({id}); break;
        case 2: sim.remove_cells({id}); break;
        case 3: sim.set_type({id}, 1 - sim.tissue().face(id)->data().type); break;
        case 4:
        {
          HE he = sim.tissue().face(id)->he();
          if (he->pair()->face()->is_cell())
            sim.fuse_across(he->edge().idx());
          break;
        }
        case 5: sim.resize_cells({id}, 1.5); break;
        case 6:
          for (EH eh : sim.tissue().edges())
            if ((eh->he()->face()->is_outside() || eh->he()->pair()->face()->is_outside()) && sim.add_cell(eh.idx()))
              break;
      }
      if (!runs(sim, 40))
        return;
      const std::string bad = sim.tissue().check();
      check::report(bad.empty(), "mesh is valid", __FILE__, __LINE__, bad);
      if (!bad.empty())
        return;
      CHECK(!sim.myosin().unfilled(sim.tissue()));
      for (FH fh : sim.tissue().faces())
        for (HE he : sim.tissue().around(fh))
          CHECK(he->data().myo >= 0.0 && he->data().myo <= 1.0);
    }
  }
}

TEST("contractile tissues survive random editing")
{
  for (int s = 1; s <= 4; s++)
  {
    edit_active(true, false, true, -0.4, s);
    edit_active(false, false, true, -0.4, s);
  }
}

TEST("extensile tissues survive random editing")
{
  for (int s = 1; s <= 4; s++)
  {
    edit_active(true, true, false, 0.3, s);
    edit_active(false, true, true, 0.3, s);
  }
}
