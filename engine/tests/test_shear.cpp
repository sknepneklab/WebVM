// A sheared periodic box: images, stress, moduli, wet friction, flow, and states at rest.

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

namespace
{
  void make(Simulation& sim, int cells, double p0, bool regular = false, std::uint32_t seed = 1)
  {
    TissueSpec spec;
    spec.cells = cells;
    if (regular)
      spec.lattice = Lattice::Hexagonal;
    sim.create_periodic(spec, seed);
    sim.set_target(0, 1.0, p0);
    sim.refresh();
  }

  void set(Simulation& sim, double k_area, double k_perimeter)
  {
    sim.forces().get("area").set("k", 0, k_area);
    sim.forces().get("perimeter").set("k", 0, k_perimeter);
    sim.refresh();
  }

  Shear::Settings oscillating(double amplitude, double period)
  {
    Shear::Settings s;
    s.mode = Shear::Mode::Oscillating;
    s.amplitude = amplitude;
    s.period = period;
    return s;
  }

  Shear::Settings steady(double rate)
  {
    Shear::Settings s;
    s.mode = Shear::Mode::Steady;
    s.rate = rate;
    return s;
  }

  Shear::Settings quasistatic(double step)
  {
    Shear::Settings s;
    s.mode = Shear::Mode::Quasistatic;
    s.step = step;
    return s;
  }

  //! Deform without letting anything move by itself.
  void deform(Simulation& sim, double strain)
  {
    sim.tissue().shear(strain);
    sim.tissue().update_geometry();
    sim.refresh();
  }

  double area(Simulation& sim)
  {
    double sum = 0.0;
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell())
        sum += fh->data().area;
    return sum;
  }

  //! Run until a new cycle has been measured so many times.
  Shear::Cycle cycles(Simulation& sim, int n)
  {
    while (sim.shear().cycle().number < n)
      if (sim.run(20) < 20)
      {
        check::report(false, "the run goes on", __FILE__, __LINE__, sim.message());
        break;
      }
    return sim.shear().cycle();
  }
}

TEST("the shortest image in a sheared box is the shortest of all")
{
  RNG rng(1);
  for (const auto& [lx, ly] : {std::pair<double, double>{10.0, 8.0}, {7.0, 7.0}, {20.0, 5.0}, {3.0, 11.0}})
    for (int k = 0; k < 400; k++)
    {
      const Box box(lx, ly, 6.0*rng.drnd() - 3.0);
      const Vec d(4.0*lx*(rng.drnd() - 0.5), 4.0*ly*(rng.drnd() - 0.5));
      double shortest = 1e300;
      for (int j = -12; j <= 12; j++)
        for (int i = -30; i <= 30; i++)
          shortest = std::min(shortest, (d - Vec(i*lx + j*box.strain()*ly, j*ly)).len());
      const Vec m = box.min_image(d), w = box.wrap(d);
      CHECK_CLOSE(m.len(), shortest, 1e-9);
      CHECK(std::fabs(w.x) <= 0.5*lx + 1e-9 && std::fabs(w.y) <= 0.5*ly + 1e-9);
      // The difference to the original is a lattice vector.
      for (const Vec& q : {d - m, d - w})
      {
        const double j = std::nearbyint(q.y/ly), i = (q.x - j*box.strain()*ly)/lx;
        CHECK_CLOSE(q.y, j*ly, 1e-9);
        CHECK_CLOSE(i, std::nearbyint(i), 1e-9);
      }
    }
}

TEST("shear changes shapes but no area, and shearing back restores the tissue")
{
  Simulation sim;
  make(sim, 200, 3.7);
  const double E = sim.forces().energy();
  std::vector<double> A;
  for (FH fh : sim.tissue().faces())
    A.push_back(fh->data().area);
  for (double strain : {0.1, 0.5, -0.7, 3.3})
  {
    deform(sim, strain);
    CHECK_VALID(sim);
    CHECK_CLOSE(area(sim), sim.tissue().box().area(), 1e-9);
    double worst = 0.0;
    for (FH fh : sim.tissue().faces())
      worst = std::max(worst, std::fabs(fh->data().area - A[fh.idx()]));
    // At a strain of 3.3 cells are longer than what the shortest image can follow in one go, so only up to 1.
    if (std::fabs(strain) < 1.0)
      CHECK_CLOSE(worst, 0.0, 1e-10);
  }
  deform(sim, 0.0);
  CHECK_CLOSE(sim.forces().energy(), E, 1e-9*E);
}

TEST("the shear stress is the change of the energy with the strain")
{
  Simulation sim;
  make(sim, 150, 3.5);
  sim.integrator().dt = 0.01;
  sim.run(50);
  const double h = 1e-5;
  for (double strain : {0.0, 0.2, -0.35})
  {
    deform(sim, strain + h);
    const double up = sim.forces().energy();
    deform(sim, strain - h);
    const double down = sim.forces().energy();
    deform(sim, strain);
    CHECK_CLOSE(sim.mean_stress().xy, (up - down)/(2*h)/area(sim), 1e-7);
    CHECK(std::fabs(sim.mean_stress().xy) > 1e-4);
  }
}

TEST("the modulus of a known response comes out exactly, also if the stress drifts")
{
  for (double dt : {0.01, 0.07, 1.0})
  {
    Shear shear;
    const double amplitude = 0.02, period = 7.0, omega = 2.0*M_PI/period, start = 0.3;
    shear.set(oscillating(amplitude, period), start);
    double strain = start, time = 0.0;
    int cycle = 0;
    auto stress = [&] { return 0.5 + 0.03*time + 1.7*(strain - start) + 0.4*shear.rate()/omega; };
    if (shear.wants_stress())
      shear.take_stress(stress());
    while (shear.cycle().number < 3)
    {
      const double h = shear.time_step(dt);
      CHECK(h <= dt + 1e-12);
      strain = shear.advance(strain, h);
      time += h;
      CHECK(std::fabs(strain - start) <= amplitude*(1.0 + 1e-12));
      if (shear.wants_stress())
        shear.take_stress(stress());
      if (shear.cycle().number > cycle)
      {
        cycle = shear.cycle().number;
        CHECK_CLOSE(time, cycle*period, 1e-9);
        CHECK_CLOSE(strain, start, 1e-12);
        CHECK_CLOSE(shear.cycle().storage, 1.7, 1e-9);
        CHECK_CLOSE(shear.cycle().loss, 0.4, 1e-9);
      }
    }
    CHECK_CLOSE(shear.cycle().change, 0.0, 1e-9);
  }
}

TEST("an oscillation goes on smoothly if its period or amplitude is changed")
{
  Shear shear;
  shear.set(oscillating(0.1, 10.0), 0.0);
  double strain = 0.0, most_step = 0.0;
  for (int k = 0; k < 20000; k++)
  {
    if (k == 333)
      shear.set(oscillating(0.1, 4.0), strain);
    if (k == 1111)
      shear.set(oscillating(0.02, 4.0), strain);
    if (k == 2222)
    {
      shear.measure_again();
      CHECK(shear.cycle().number == 0);
    }
    const double before = strain;
    strain = shear.advance(strain, shear.time_step(0.01));
    most_step = std::max(most_step, std::fabs(strain - before));
    if (shear.wants_stress())
      shear.take_stress(strain);
  }
  CHECK(most_step < 0.1*2.0*M_PI/4.0*0.0101);
  CHECK(shear.cycle().number > 40);
  CHECK_CLOSE(shear.cycle().storage, 1.0, 1e-9);
  CHECK_CLOSE(shear.cycle().loss, 0.0, 1e-9);
}

TEST("a honeycomb under small oscillating shear is a standard linear solid")
{
  // Tong, Sknepnek and Kosmrlj, PLoS Comput. Biol. 18, e1010135 (2022). There the energy is K/2 (A - A0)^2 +
  // Gamma/2 (P - P0)^2, and the box is as large as the tissue wants it to be. Here the box is given, so we look
  // for the A0 at which the pressure vanishes.
  const double k_area = 1.0, k_perimeter = 0.289, p_c = std::sqrt(8.0*std::sqrt(3.0));
  for (double p0 : {3.4, 3.65})
  {
    double low = 1.0, high = 3.0;
    for (int k = 0; k < 60; k++)
    {
      const double A0 = 0.5*(low + high);
      (2.0*k_area*(1.0 - A0) + k_perimeter*(p_c - p0*std::sqrt(A0))*p_c > 0.0 ? low : high) = A0;
    }
    const double A0 = low;
    const double soft = k_area*(A0 - 1.0);                                        // G' at low frequency, K A0 (1 - alpha^2)/2
    const double stiff = [&]
    {
      // G' at high frequency: nothing relaxes, so it is the change of the energy with an affine shear.
      Simulation sim;
      make(sim, 60, p0, true);
      sim.set_target(0, A0, p0);
      set(sim, k_area, k_perimeter);
      const double h = 1e-3, middle = sim.forces().energy();
      deform(sim, h);
      const double up = sim.forces().energy();
      deform(sim, -h);
      return (up - 2.0*middle + sim.forces().energy())/(h*h)/area(sim);
    }();

    std::vector<Shear::Cycle> found;
    const std::vector<double> period = {60.0, 6.0, 0.6};
    for (double T : period)
    {
      Simulation sim;
      make(sim, 60, p0, true);
      sim.set_target(0, A0, p0);
      set(sim, k_area, k_perimeter);
      CHECK_CLOSE(sim.mean_stress().xx, 0.0, 1e-9);
      sim.integrator().dt = std::min(0.02, T/400.0);
      sim.set_shear(oscillating(1e-4, T));
      Shear::Cycle c = cycles(sim, 2);
      while (c.change > 1e-6 && c.number < 60)
        c = cycles(sim, c.number + 1);
      found.push_back(c);
    }
    // One relaxation time explains all three.
    const double E1 = stiff - soft, x = (found[1].storage - soft)/found[1].loss;
    CHECK(stiff > soft && soft > 0.0);
    for (std::size_t k = 0; k < period.size(); k++)
    {
      const double y = x*period[1]/period[k];
      CHECK_CLOSE(found[k].storage, soft + E1*y*y/(1.0 + y*y), 0.01*stiff);
      CHECK_CLOSE(found[k].loss, E1*y/(1.0 + y*y), 0.01*stiff);
    }
    std::printf("        p0 %.2f: G' %.4f (low), %.4f (high); relaxation time %.3f\n", p0, soft, stiff, x*period[1]/(2.0*M_PI));
  }
}

TEST("wet friction resists the shear as its definition says")
{
  Simulation sim;
  make(sim, 80, 3.6);
  std::vector<int> cells;
  for (FH fh : sim.tissue().faces())
    if (fh.idx() % 3 == 0)
      cells.push_back(fh.idx());
  sim.set_type(cells, 1);
  sim.wet().enabled = true;
  const double surface = 0.7, rate = 0.3;
  for (int type : {0, 1})
  {
    sim.wet().set("contact", type, 1.0 + type);
    sim.wet().set("side", type, 0.5 + type);
    sim.wet().set("shape", type, 2.0 - type);
  }
  for (double strain : {0.0, 0.37})
  {
    deform(sim, strain);
    Tissue& t = sim.tissue();
    CHECK(sim.wet().solve(t, surface, sim.topology().version(), rate).empty());

    // Every difference of two velocities, with the part due to the shear. Its reaction acts on the vertices with the same weights.
    std::map<int, Vec> push;
    double lost = 0.0, work = 0.0, driven = 0.0;
    SymTensor moment;
    auto pair = [&](double friction, const std::map<int, double>& row, const Vec& apart)
    {
      Vec q(rate*apart.y, 0.0);
      for (const auto& [i, w] : row)
        q += w*t.vertex(i)->data().vel;
      lost += friction*q.len2();
      driven += friction*rate*apart.y*q.x;
      moment += friction*SymTensor{apart.x*q.x, 0.5*(apart.x*q.y + apart.y*q.x), apart.y*q.y};
      for (const auto& [i, w] : row)
        push[i] += (friction*w)*q;
    };
    auto mean = [&](FH fh, double sign, std::map<int, double>& row)
    {
      for (HE he : t.around(fh))
        row[he->from().idx()] += sign/fh->nsides;
    };
    auto middle = [&](FH fh)
    {
      Vec r, sum;
      for (HE he : t.around(fh))
      {
        sum += r;
        r += he->data().l;
      }
      return (1.0/fh->nsides)*sum;                 // seen from the first vertex
    };
    std::map<int, double> side;
    std::map<int, int> count;
    for (FH fh : t.faces())
    {
      Vec r;
      const Vec m = middle(fh);
      for (HE he : t.around(fh))
      {
        std::map<int, double> row;
        mean(fh, -1.0, row);
        row[he->from().idx()] += 1.0;
        pair(sim.wet().get("shape", fh->data().type)/fh->nsides, row, r - m);
        r += he->data().l;
        side[he->from().idx()] += sim.wet().get("side", fh->data().type);
        count[he->from().idx()]++;
      }
    }
    for (VH vh : t.vertices())
      pair(surface, {{vh.idx(), 1.0}}, Vec());       // the surface deforms with the box
    for (EH eh : t.edges())
    {
      const int i = eh->he()->from().idx(), j = eh->he()->to().idx();
      pair(0.5*(side[i]/count[i] + side[j]/count[j]), {{i, 1.0}, {j, -1.0}}, -eh->he()->data().l);
      FH a = eh->he()->face(), b = eh->he()->pair()->face();
      std::map<int, double> row;
      mean(a, 1.0, row);
      mean(b, -1.0, row);
      HE ha = *t.around(a).begin(), hb = *t.around(b).begin();
      const Vec d = t.box().min_image(ha->from()->r + middle(a) - hb->from()->r - middle(b));
      pair(0.5*(sim.wet().get("contact", a->data().type) + sim.wet().get("contact", b->data().type)), row, d);
    }
    for (VH vh : t.vertices())
    {
      CHECK_CLOSE((push[vh.idx()] - vh->data().force).len(), 0.0, 1e-7);
      work += dot(vh->data().force, vh->data().vel);
    }

    // What the forces do not supply, the shear does.
    CHECK_CLOSE(driven + work, lost, 1e-8*lost);

    // Friction does not act along the line between two places, so its stress has a part that is not symmetric. We leave
    // that out, as in Phys. Rev. Research 5, 013143 (2023).
    sim.wet().add_stress(t, rate);
    SymTensor viscous;
    for (FH fh : t.faces())
      viscous += fh->data().area*fh->data().viscous;
    CHECK_CLOSE(viscous.xx, moment.xx, 1e-9*lost);
    CHECK_CLOSE(viscous.xy, moment.xy, 1e-9*lost);
    CHECK_CLOSE(viscous.yy, moment.yy, 1e-9*lost);
    CHECK(viscous.xy > 0.0);
  }
}

TEST("friction between the cells of a honeycomb adds a viscosity to its response")
{
  // Phys. Rev. Research 5, 013143 (2023): with friction on the surface alone, G'' ~ 1/omega at high frequency. Friction
  // between neighbours adds a term ~ omega. In a honeycomb all neighbours pull equally, so nothing else changes, and
  // the viscosity follows from the distances between neighbours: sqrt(3)/2 times the coefficient.
  const double contact = 0.02;
  std::vector<Shear::Cycle> dry, wet;
  for (bool rub : {false, true})
    for (double T : {2.0, 0.2, 0.1})
    {
      Simulation sim;
      make(sim, 60, 3.5, true);
      if (rub)
      {
        sim.wet().enabled = true;
        sim.wet().set("side", 0, 0.0);
        sim.wet().set("shape", 0, 0.0);
        sim.wet().set("contact", 0, contact);
      }
      sim.integrator().dt = T/200.0;
      sim.set_shear(oscillating(1e-4, T));
      Shear::Cycle c = cycles(sim, 2);
      while (c.change > 1e-5 && c.number < 200)
        c = cycles(sim, c.number + 1);
      (rub ? wet : dry).push_back(c);
    }
  CHECK_CLOSE(dry[2].loss/dry[1].loss, 0.5, 0.03);
  for (int k = 0; k < 3; k++)
  {
    const double omega = 2.0*M_PI/std::vector<double>{2.0, 0.2, 0.1}[k], extra = 0.5*std::sqrt(3.0)*contact*omega;
    CHECK_CLOSE(wet[k].storage, dry[k].storage, 0.002*dry[k].storage);
    CHECK_CLOSE(wet[k].loss - dry[k].loss, extra, 0.002*extra);
  }
}

TEST("flow and rates of deformation of a tissue that only follows the shear")
{
  Simulation sim;
  make(sim, 150, 3.7);
  set(sim, 0.0, 0.0);
  sim.topology().t1_enabled = false;
  sim.constraints().enabled = false;
  sim.integrator().dt = 0.01;
  sim.graner().interval = 0.05;
  sim.graner().memory = 0.0;
  const double rate = 0.05;
  sim.set_shear(steady(rate));
  CHECK(sim.run(400) == 400);
  CHECK_CLOSE(sim.tissue().box().strain(), rate*4.0, 1e-12);
  CHECK_CLOSE(sim.flow().shear_rate(), rate, 1e-9);
  double fastest = 0.0;
  for (FH fh : sim.tissue().faces())
    fastest = std::max({fastest, sim.flow().velocity(fh).len(), fh->data().vel.len()});
  CHECK_CLOSE(fastest, 0.0, 1e-9);
  LinkSums sums;
  for (FH fh : sim.tissue().faces())
    if (const LinkSums* s = sim.graner().sums(fh))
      sums += *s;
  CHECK_CLOSE(sums.total_rate().xy, 0.5*rate, 0.02*rate);
  CHECK_CLOSE(sums.rotation_rate(), -0.5*rate, 0.02*rate);
  CHECK_CLOSE(sums.total_rate().xx, 0.0, 0.02*rate);
  CHECK_CLOSE(sums.rearrangement_rate().xy, 0.0, 1e-9);
}

TEST("the flow field sees the copies of a sheared box where they are")
{
  Simulation sim;
  make(sim, 150, 3.7);
  deform(sim, 0.43);
  Tissue& t = sim.tissue();
  Flow flow;
  flow.start(t);
  RNG rng(2);
  for (FH fh : t.faces())
    fh->data().flow = Vec(rng.drnd() - 0.5, rng.drnd() - 0.5);
  flow.step(t, 1e-12);
  const double width = 1.5;
  const FlowField field(t, flow, width);
  for (int k = 0; k < 200; k++)
  {
    const Vec r(t.box().lx()*(rng.drnd() - 0.5), t.box().ly()*(rng.drnd() - 0.5));
    Vec sum;
    double weight = 0.0;
    for (FH fh : t.faces())
      for (int j = -2; j <= 2; j++)
        for (int i = -3; i <= 3; i++)
        {
          const Vec d = fh->data().rc + Vec(i*t.box().lx() + j*0.43*t.box().ly(), j*t.box().ly()) - r;
          const double w = std::exp(-0.5*d.len2()/(width*width));
          sum += w*flow.velocity(fh);
          weight += w;
        }
    const Vec v = (1.0/weight)*sum;
    CHECK_CLOSE((field.at(r).v - v).len(), 0.0, 0.03*flow.velocity(t.face(0)).len() + 0.01);
  }
}

TEST("in quasi-static shear the tissue comes to rest at every strain")
{
  Simulation sim;
  make(sim, 100, 3.7);
  CHECK(sim.relax(20000));
  sim.set_shear(quasistatic(0.01));
  double last = -1.0, before = 0.0, energy = 0.0, stress = 0.0, most = 0.0;
  int states = 0, compared = 0;
  while (last < 1.5)
  {
    CHECK(sim.run(1) == 1);
    const auto now = sim.sheared();
    if (now.rate > 0.0 && now.strain > last)
    {
      if (last >= 0.0)
        CHECK_CLOSE(now.strain - last, 0.01, 1e-12);
      // Between two flips the energy follows from the stress.
      if (last >= 0.0 && sim.topology().events().t1 == static_cast<int>(before))
      {
        CHECK_CLOSE((now.energy - energy)/0.01/sim.tissue().box().area(), 0.5*(now.stress.xy + stress), 0.03*std::max(0.05, now.stress.xy));
        compared++;
      }
      last = now.strain;
      energy = now.energy;
      stress = now.stress.xy;
      most = std::max(most, stress);
      before = sim.topology().events().t1;
      states++;
    }
  }
  CHECK_VALID(sim);
  CHECK(states > 100 && compared > 30);
  CHECK(sim.sheared().given_up == 0);
  CHECK(most > 0.1);
  CHECK(sim.topology().lasting_flips() > 10);
  CHECK_CLOSE(sim.time(), last, 1e-9);
}

TEST("a soft tissue only resists beyond some strain")
{
  // Huang et al., Phys. Rev. Lett. 128, 178001 (2022): no stress at first for p0 > 3.81, and strain stiffening after that.
  double at[2] = {0.0, 0.0};
  Simulation sim;
  make(sim, 200, 3.9);
  set(sim, 0.0, 1.0);
  CHECK(sim.relax(20000));
  sim.set_shear(quasistatic(0.01));
  while (sim.sheared().strain < 1.0)
  {
    sim.run(1);
    const auto now = sim.sheared();
    if (now.rate > 0.0 && std::fabs(now.strain - 0.1) < 0.001)
      at[0] = now.stress.xy;
    if (now.rate > 0.0 && std::fabs(now.strain - 1.0) < 0.001)
      at[1] = now.stress.xy;
  }
  CHECK_CLOSE(at[0], 0.0, 1e-4);
  CHECK(at[1] > 0.02);
}

TEST("a tissue under steady shear flows and stays whole")
{
  Simulation sim;
  make(sim, 150, 3.7);
  sim.integrator().dt = 0.01;
  sim.set_shear(steady(0.2));
  CHECK(sim.run(3000) == 3000);
  CHECK_VALID(sim);
  CHECK_CLOSE(sim.tissue().box().strain(), 6.0, 1e-9);
  CHECK_CLOSE(area(sim), sim.tissue().box().area(), 1e-8);
  CHECK(sim.num_folded() == 0);
  CHECK(sim.topology().lasting_flips() > 100);
  sim.set_shear(Shear::Settings());
  sim.run(10);
  CHECK_CLOSE(sim.tissue().box().strain(), 6.0, 1e-9);
}

TEST("shear is refused where it makes no sense")
{
  Simulation open;
  TissueSpec spec;
  spec.cells = 50;
  open.create_open(spec, 1);
  bool refused = false;
  try { open.set_shear(steady(0.1)); }
  catch (const std::invalid_argument&) { refused = true; }
  CHECK(refused);

  Simulation sim;
  make(sim, 50, 3.7);
  sim.integrator().dt = 1.0;
  sim.set_shear(steady(10.0));
  CHECK(sim.run(5) == 0 && !sim.message().empty());
  sim.integrator().dt = 0.01;
  sim.forces().get("propulsion").set("f", 0, 0.1);
  sim.set_shear(quasistatic(0.01));
  CHECK(sim.run(5) == 0 && !sim.message().empty());
}
