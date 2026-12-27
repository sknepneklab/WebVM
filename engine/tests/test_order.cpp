// The order of cell shapes: Minkowski tensors of polygons, averages over circles and how they decay.

#include <algorithm>
#include <cmath>
#include <vector>

#include "check.hpp"
#include "order.hpp"
#include "snapshot.hpp"

using namespace webvm;

namespace
{
  constexpr double degree = M_PI/180.0;

  PAtic order_of(const std::vector<Vec>& polygon)
  {
    Outline outline;
    for (std::size_t i = 0; i < polygon.size(); i++)
      outline.add(polygon[(i + 1) % polygon.size()] - polygon[i]);
    return outline.order();
  }

  std::vector<Vec> regular(int n, double angle, double size = 1.0)
  {
    std::vector<Vec> polygon;
    for (int i = 0; i < n; i++)
      polygon.push_back(size*Vec(std::cos(angle + 2.0*M_PI*i/n), std::sin(angle + 2.0*M_PI*i/n)));
    return polygon;
  }

  //! Difference of two directions that repeat p times in a full turn.
  double apart(double a, double b, int p) { return std::fabs(std::remainder(a - b, 2.0*M_PI/p)); }

  //! The same from the definition, with angles and an integral over many short pieces of the outline.
  PAtic integrated(Tissue& t, FH fh)
  {
    PAtic sum;
    double length = 0.0;
    for (HE he : t.around(fh))
    {
      const Vec side = t.box().min_image(he->to()->r - he->from()->r);
      const double theta = std::atan2(-side.x, side.y);
      for (int piece = 0; piece < 7; piece++)
      {
        for (int p = 2; p <= 6; p++)
          sum[p] += side.len()/7.0*std::polar(1.0, p*theta);
        length += side.len()/7.0;
      }
    }
    PAtic result;
    for (int p = 2; p <= 6; p++)
      result[p] = std::polar(std::abs(sum[p])/length, p*((std::arg(sum[p]) + M_PI)/p));
    return result;
  }

  double difference(const PAtic& a, const PAtic& b)
  {
    double worst = 0.0;
    for (int p = 2; p <= 6; p++)
      worst = std::max(worst, std::abs(a[p] - b[p]));
    return worst;
  }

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

  void shear(Simulation& sim, double strain)
  {
    sim.tissue().shear(strain);
    sim.tissue().update_geometry();
  }
}

TEST("a regular polygon has full order of its own kind, and its corners give the direction")
{
  for (int n = 3; n <= 6; n++)
    for (double angle : {0.0, 0.3, -1.1})
    {
      const PAtic order = order_of(regular(n, angle, 0.7));
      for (int p = 2; p <= 6; p++)
        CHECK_CLOSE(order.strength(p), p % n == 0 ? 1.0 : 0.0, 1e-12);
      CHECK_CLOSE(apart(order.angle(n), angle, n), 0.0, 1e-12);
    }
  // Figure 5 of the paper: a triangle with a corner on the x axis. It is also fully hexatic, with the directions in between.
  const PAtic triangle = order_of(regular(3, 0.0));
  CHECK_CLOSE(triangle.angle(3), 0.0, 1e-12);
  CHECK_CLOSE(apart(triangle.angle(6), 30.0*degree, 6), 0.0, 1e-12);
}

TEST("a rectangle is nematic along its longer side")
{
  for (double a : {1.0, 1.5, 4.0, 1000.0})
  {
    const double turn = 0.4;
    std::vector<Vec> polygon;
    for (const Vec& r : {Vec(-a, -1), Vec(a, -1), Vec(a, 1), Vec(-a, 1)})
      polygon.push_back(Vec(std::cos(turn)*r.x - std::sin(turn)*r.y, std::sin(turn)*r.x + std::cos(turn)*r.y));
    const PAtic order = order_of(polygon);
    CHECK_CLOSE(order.strength(2), (a - 1.0)/(a + 1.0), 1e-12);
    CHECK_CLOSE(order.strength(4), 1.0, 1e-12);
    CHECK_CLOSE(order.strength(3) + order.strength(5), 0.0, 1e-12);
    if (a > 1.0)
      CHECK_CLOSE(apart(order.angle(2), turn, 2), 0.0, 1e-12);
  }
}

TEST("the irregular polygon of the paper gives the numbers in its Figure 4")
{
  // Corners measured in the figure, so the second digit can be off by one.
  const std::vector<Vec> polygon = {{-0.4509, 0.1543}, {-0.1184, -0.2611}, {0.1304, -0.3440}, {0.2965, -0.2612}, {0.2132, 0.1542}, {0.1308, 0.2373}, {-0.2016, 0.3204}};
  const PAtic order = order_of(polygon);
  const double strength[] = {0.34, 0.29, 0.22, 0.41, 0.28}, angle[] = {-36, 55, -13, -31, -21};
  for (int p = 2; p <= 6; p++)
  {
    CHECK_CLOSE(order.strength(p), strength[p - 2], 0.012);
    CHECK_CLOSE(apart(order.angle(p), angle[p - 2]*degree, p)/degree, 0.0, 1.0);
  }
}

TEST("order does not depend on place and size, turns with the cell, and changes little if the outline does")
{
  const std::vector<Vec> polygon = {{0, 0}, {1.2, -0.3}, {2.1, 0.8}, {1.0, 1.9}, {0.1, 1.2}};
  const PAtic order = order_of(polygon);
  const double turn = 0.7;
  std::vector<Vec> other;
  for (const Vec& r : polygon)
    other.push_back(Vec(3, -8) + 2.5*Vec(std::cos(turn)*r.x - std::sin(turn)*r.y, std::sin(turn)*r.x + std::cos(turn)*r.y));
  const PAtic turned = order_of(other);
  for (int p = 2; p <= 6; p++)
  {
    CHECK_CLOSE(turned.strength(p), order.strength(p), 1e-12);
    CHECK_CLOSE(apart(turned.angle(p), order.angle(p) + turn, p), 0.0, 1e-12);
  }
  // A vertex on a side changes nothing, and neither does a side without length.
  std::vector<Vec> more = polygon;
  more.insert(more.begin() + 1, 0.3*polygon[0] + 0.7*polygon[1]);
  more.push_back(polygon.back());
  CHECK_CLOSE(difference(order_of(more), order), 0.0, 1e-12);
  // Figure 6 of the paper: a short side makes a small difference.
  std::vector<Vec> cut = polygon;
  cut[0] = polygon[0] + 0.001*(polygon[1] - polygon[0]);
  cut.push_back(polygon[0] + 0.001*(polygon[4] - polygon[0]));
  CHECK(difference(order_of(cut), order) < 0.003);
}

TEST("the order of cells in a tissue is that of their outlines")
{
  for (int kind = 0; kind < 3; kind++)
  {
    Simulation sim;
    make(sim, kind != 1, 150, 4);
    if (kind == 2)
      shear(sim, 1.7);
    for (FH fh : sim.tissue().faces())
      if (fh->is_cell())
        CHECK_CLOSE(difference(shape_order(sim.tissue(), fh), integrated(sim.tissue(), fh)), 0.0, 1e-9);
  }
}

TEST("a honeycomb is hexatic at all scales, also across the edge of the box")
{
  Simulation sim;
  make(sim, true, 400, 1, Lattice::Hexagonal);
  const OrderField field(sim.tissue());
  const auto decay = field.decay();
  CHECK(decay.size() > 8);
  CHECK(decay.front().radius == 2.0);
  for (const auto& mean : decay)
  {
    for (int p = 2; p <= 5; p++)
      CHECK_CLOSE(mean.strength[p - 2], 0.0, 1e-9);
    CHECK_CLOSE(mean.strength[4], 1.0, 1e-9);
  }
  // Half the width of the box is the limit.
  const Box& box = sim.tissue().box();
  const double half = 0.5*std::min(box.lx(), box.ly())/field.cell_radius();
  CHECK(decay.back().radius <= half && decay.back().radius + 2.0 + decay.back().radius/5.0 > half);
}

TEST("averages over circles and their decay follow from adding up all cells")
{
  for (int kind = 0; kind < 4; kind++)
  {
    Simulation sim;
    make(sim, kind != 1, 200, 7);
    Tissue& t = sim.tissue();
    if (kind == 2)
      shear(sim, 0.83);
    if (kind == 1 || kind == 3)
    {
      const double wide = kind == 1 ? 1.5 : 3.5;
      std::vector<int> some;
      for (FH fh : t.faces())
        if (fh->is_cell() && t.box().min_image(fh->data().rc).len() < wide)
          some.push_back(fh.idx());
      CHECK(sim.ablate_cells(some));                   // nodes in a wound of an open tissue do not count, and circles without cells never do
    }
    const OrderField field(t);
    const double unit = field.cell_radius();
    CHECK_CLOSE(unit, std::sqrt(sim.mean_area()/M_PI), 1e-12);
    // Written differently: copies of cells are looked up one by one.
    auto average = [&](const Vec& r, double radius, int& cells)
    {
      PAtic sum;
      cells = 0;
      const Box& box = t.box();
      const int copies = box.periodic() ? 2 : 0;
      for (FH fh : t.faces())
        if (fh->is_cell())
          for (int i = -copies; i <= copies; i++)
            for (int j = -copies; j <= copies; j++)
              if ((fh->data().rc + Vec(i*box.lx() + j*box.strain()*box.ly(), j*box.ly()) - r).len() < radius*unit)
              {
                sum += integrated(t, fh);
                cells++;
              }
      sum *= cells > 0 ? 1.0/cells : 0.0;
      return sum;
    };
    std::vector<Vec> centres;
    for (FH fh : t.faces())
      if (fh->is_cell() && centres.size() < 20)
        centres.push_back(fh->data().rc);
    for (double radius : {0.1, 2.5, 6.0})
    {
      const auto averages = field.averages(centres, radius);
      for (std::size_t k = 0; k < centres.size(); k++)
      {
        int cells = 0;
        CHECK_CLOSE(difference(averages[k], average(centres[k], radius, cells)), 0.0, 1e-9);
        CHECK(cells >= 1);
      }
    }
    // A coarse grid makes the comparison quick. The nodes are worked out as in the paper: the middles of equal squares.
    Vec low(1e300, 1e300), high(-1e300, -1e300);
    if (t.box().periodic())
    {
      high = Vec(0.5*t.box().lx(), 0.5*t.box().ly());
      low = -high;
    }
    else
      for (VH vh : t.vertices())
      {
        low = Vec(std::min(low.x, vh->r.x), std::min(low.y, vh->r.y));
        high = Vec(std::max(high.x, vh->r.x), std::max(high.y, vh->r.y));
      }
    const auto decay = field.decay(50);
    const double spacing = std::sqrt((high.x - low.x)*(high.y - low.y)/50.0);
    const int nx = std::lround((high.x - low.x)/spacing), ny = std::lround((high.y - low.y)/spacing);
    for (std::size_t k = 0; k < decay.size(); k += 3)
    {
      PAtic mean;
      int nodes = 0;
      for (int i = 0; i < nx; i++)
        for (int j = 0; j < ny; j++)
        {
          const Vec r(low.x + (i + 0.5)*(high.x - low.x)/nx, low.y + (j + 0.5)*(high.y - low.y)/ny);
          if (!t.box().periodic())
          {
            // The angles at which the sides of a cell are seen add up to a full turn only from inside.
            bool inside = false;
            for (FH fh : t.faces())
            {
              double turn = 0.0;
              if (fh->is_cell())
                for (HE he : t.around(fh))
                  turn += std::atan2(cross(he->from()->r - r, he->to()->r - r), dot(he->from()->r - r, he->to()->r - r));
              inside = inside || turn > M_PI;
            }
            if (!inside)
              continue;
          }
          int cells = 0;
          const PAtic here = average(r, decay[k].radius, cells);
          if (cells == 0)
            continue;
          nodes++;
          for (int p = 2; p <= 6; p++)
            mean[p] += std::abs(here[p]);
        }
      CHECK(nodes > 25);
      for (int p = 2; p <= 6; p++)
        CHECK_CLOSE(decay[k].strength[p - 2], std::abs(mean[p])/nodes, 1e-9);
    }
  }
}

TEST("the snapshot lists the order of cells and leaves out wounds")
{
  Simulation sim;
  make(sim, true, 120, 2);
  int some = -1;
  for (FH fh : sim.tissue().faces())
    if (fh->is_cell())
      some = fh.idx();
  CHECK(sim.ablate_cells({some}));
  Snapshot snapshot;
  snapshot.update_connectivity(sim);
  for (double radius : {0.0, 3.0})
  {
    std::vector<float> order;
    snapshot.order(sim, radius, order);
    CHECK(order.size() == 10*snapshot.cell_id.size());
    int wounds = 0;
    for (std::size_t k = 0; k < snapshot.cell_id.size(); k++)
    {
      FH fh = sim.tissue().face(snapshot.cell_id[k]);
      if (!fh->is_cell())
      {
        wounds++;
        CHECK(std::isnan(order[10*k]) && std::isnan(order[10*k + 9]));
        continue;
      }
      const PAtic expected = radius > 0.0 ? OrderField(sim.tissue()).averages({fh->data().rc}, radius)[0] : shape_order(sim.tissue(), fh);
      for (int p = 2; p <= 6; p++)
      {
        CHECK_CLOSE(order[10*k + 2*(p - 2)], expected[p].real(), 1e-6);
        CHECK_CLOSE(order[10*k + 2*(p - 2) + 1], expected[p].imag(), 1e-6);
      }
    }
    CHECK(wounds == 1);
  }
}
