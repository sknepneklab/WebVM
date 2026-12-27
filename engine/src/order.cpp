#include "order.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  void Outline::add(const Vec& side)
  {
    const double length = side.len();
    if (!(length > 0.0))
      return;
    // exp(i theta_n). The normal is the side turned by -90 degrees.
    const std::complex<double> normal(side.y/length, -side.x/length);
    std::complex<double> power = normal;
    for (auto& v : _sum.value)
    {
      power *= normal;
      v -= length*power;                               // the minus sign turns theta_p by pi/p
    }
    _length += length;
  }

  PAtic Outline::order() const
  {
    PAtic result = _sum;
    result *= _length > 0.0 ? 1.0/_length : 0.0;
    return result;
  }

  PAtic shape_order(Tissue& tissue, FH cell)
  {
    Outline outline;
    for (HE he : tissue.around(cell))
      outline.add(he->data().l);
    return outline.order();
  }

  OrderField::OrderField(Tissue& tissue) : _tissue{tissue}
  {
    double area = 0.0;
    for (FH fh : tissue.faces())
      if (fh->is_cell())
      {
        _cells.push_back({fh->data().rc, shape_order(tissue, fh)});
        area += fh->data().area;
      }
    if (!_cells.empty() && area > 0.0)
      _cell_radius = std::sqrt(area/_cells.size()/M_PI);
    const Box& box = tissue.box();
    if (box.periodic())
    {
      _high = Vec(0.5*box.lx(), 0.5*box.ly());
      _low = -_high;
      return;
    }
    _low = Vec(1e300, 1e300);
    _high = -_low;
    for (VH vh : tissue.vertices())
    {
      _low = Vec(std::min(_low.x, vh->r.x), std::min(_low.y, vh->r.y));
      _high = Vec(std::max(_high.x, vh->r.x), std::max(_high.y, vh->r.y));
    }
  }

  double OrderField::limited(double radius) const
  {
    return std::min(radius*_cell_radius, 0.5*std::min(_high.x - _low.x, _high.y - _low.y));
  }

  std::vector<PAtic> OrderField::averages(const std::vector<Vec>& points, double radius) const
  {
    const double R = limited(radius);
    std::vector<PAtic> result;
    if (!(R > 0.0))
      return std::vector<PAtic>(points.size());
    const Bins<PAtic> bins(_tissue.box(), _cells, R);
    for (const Vec& r : points)
    {
      PAtic sum;
      int cells = 0;
      bins.near(r, [&](const PAtic& order, const Vec& d)
      {
        if (d.len2() < R*R)
        {
          sum += order;
          cells++;
        }
      });
      sum *= cells > 0 ? 1.0/cells : 0.0;
      result.push_back(sum);
    }
    return result;
  }

  std::vector<OrderField::Mean> OrderField::decay(int most_nodes) const
  {
    std::vector<Mean> result;
    const double width = _high.x - _low.x, height = _high.y - _low.y;
    if (_cells.empty() || !(width > 0.0) || !(height > 0.0))
      return result;
    const double largest = limited(1e300)/_cell_radius;
    for (int radius = 2; radius <= largest; radius += std::max(1, radius/5))
      result.push_back({static_cast<double>(radius), {}});
    if (result.empty())
      return result;

    // All radii are whole numbers, so the whole part of the distance tells which circles are the first to contain a cell.
    std::vector<int> ring(static_cast<int>(result.back().radius), 0);
    for (int d = 0, k = 0; d < static_cast<int>(ring.size()); d++)
    {
      while (result[k].radius <= d)
        k++;
      ring[d] = k;
    }

    const double spacing = std::max(_cell_radius, std::sqrt(width*height/most_nodes));
    const int nx = std::max(1, static_cast<int>(std::lround(width/spacing))), ny = std::max(1, static_cast<int>(std::lround(height/spacing)));
    const double dx = width/nx, dy = height/ny;
    auto node = [&](int i, int j) { return Vec(_low.x + (i + 0.5)*dx, _low.y + (j + 0.5)*dy); };

    // A periodic box is full. Otherwise only nodes inside a cell count.
    std::vector<char> inside(nx*ny, _tissue.box().periodic());
    if (!_tissue.box().periodic())
      for (FH fh : _tissue.faces())
      {
        if (!fh->is_cell())
          continue;
        Vec low(1e300, 1e300), high(-1e300, -1e300);
        for (HE he : _tissue.around(fh))
        {
          const Vec r = he->from()->r;
          low = Vec(std::min(low.x, r.x), std::min(low.y, r.y));
          high = Vec(std::max(high.x, r.x), std::max(high.y, r.y));
        }
        const int i1 = std::min(nx - 1, static_cast<int>((high.x - _low.x)/dx)), j1 = std::min(ny - 1, static_cast<int>((high.y - _low.y)/dy));
        for (int j = std::max(0, static_cast<int>((low.y - _low.y)/dy)); j <= j1; j++)
          for (int i = std::max(0, static_cast<int>((low.x - _low.x)/dx)); i <= i1; i++)
          {
            const Vec r = node(i, j);
            bool in = false;
            for (HE he : _tissue.around(fh))
            {
              const Vec a = he->from()->r, b = he->to()->r;
              if ((a.y > r.y) != (b.y > r.y) && r.x < a.x + (r.y - a.y)*(b.x - a.x)/(b.y - a.y))
                in = !in;
            }
            if (in)
              inside[j*nx + i] = 1;
          }
      }

    const double reach2 = std::pow(result.back().radius*_cell_radius, 2);
    std::vector<int> nodes(result.size(), 0);
    std::vector<PAtic> sum(result.size());
    std::vector<int> cells(result.size());
    for (int j = 0; j < ny; j++)
      for (int i = 0; i < nx; i++)
      {
        if (!inside[j*nx + i])
          continue;
        const Vec r = node(i, j);
        std::fill(sum.begin(), sum.end(), PAtic());
        std::fill(cells.begin(), cells.end(), 0);
        for (const auto& cell : _cells)
        {
          const double d2 = _tissue.box().min_image(cell.r - r).len2();
          if (d2 >= reach2)
            continue;
          const int k = ring[std::min(static_cast<int>(ring.size()) - 1, static_cast<int>(std::sqrt(d2)/_cell_radius))];
          sum[k] += cell.what;
          cells[k]++;
        }
        PAtic total;
        int count = 0;
        for (std::size_t k = 0; k < result.size(); k++)
        {
          total += sum[k];
          count += cells[k];
          if (count == 0)
            continue;
          nodes[k]++;
          for (int p = 0; p < PAtic::count; p++)
            result[k].strength[p] += std::abs(total.value[p])/count;
        }
      }
    for (std::size_t k = 0; k < result.size(); k++)
      for (double& s : result[k].strength)
        s = nodes[k] > 0 ? s/nodes[k] : 0.0;
    return result;
  }

}
