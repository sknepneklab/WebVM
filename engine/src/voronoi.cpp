#include "voronoi.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <stdexcept>

#include "box.hpp"

namespace webvm
{

  namespace
  {
    //! Corner of a polygon that is being cut, with the seed across the side that starts there.
    struct Corner
    {
      Vec r;
      int across;
    };
  }

  // Every cell is cut out of a large square by the bisectors between its seed
  // and the seeds around it. A corner belongs to three cells and is recognised
  // by their numbers, so all three refer to the same point.
  Tessellation voronoi(const std::vector<Vec>& seeds, double lx, double ly)
  {
    const int n = static_cast<int>(seeds.size());
    if (n < 16)
      throw std::invalid_argument("A tissue needs at least 16 cells.");
    const Box box(lx, ly);
    const double spacing = std::sqrt(lx*ly/n);
    const int mx = std::max(1, static_cast<int>(lx/spacing)), my = std::max(1, static_cast<int>(ly/spacing));
    const double bin = std::min(lx/mx, ly/my);
    std::vector<std::vector<int>> grid(mx*my);
    auto column = [&](double x) { return std::min(mx - 1, std::max(0, static_cast<int>((x/lx + 0.5)*mx))); };
    auto row = [&](double y) { return std::min(my - 1, std::max(0, static_cast<int>((y/ly + 0.5)*my))); };
    for (int i = 0; i < n; i++)
      grid[row(seeds[i].y)*mx + column(seeds[i].x)].push_back(i);

    Tessellation t;
    t.polygons.resize(n);
    t.centroids.resize(n);
    std::map<std::array<int, 3>, std::pair<int, int>> corners;    // three seeds -> point, number of cells that found it
    std::vector<Corner> polygon, cut;

    for (int i = 0; i < n; i++)
    {
      const Vec s = seeds[i];
      const double w = 0.5*std::max(lx, ly);
      polygon = {{Vec(-w, -w), -1}, {Vec(w, -w), -1}, {Vec(w, w), -1}, {Vec(-w, w), -1}};
      const int cx = column(s.x), cy = row(s.y);
      for (int ring = 0; 2*ring + 1 <= std::max(mx, my) + 1; ring++)
      {
        double reach2 = 0.0;
        for (const Corner& c : polygon)
          reach2 = std::max(reach2, c.r.len2());
        const double nearest = (ring - 1)*bin;                    // no seed in this ring is closer
        if (nearest > 0.0 && nearest*nearest > 4.0*reach2)
          break;

        std::vector<std::pair<double, int>> candidates;
        for (int dy = -ring; dy <= ring; dy++)
          for (int dx = -ring; dx <= ring; dx++)
          {
            if (std::max(std::abs(dx), std::abs(dy)) != ring || 2*std::abs(dx) > mx || 2*std::abs(dy) > my)
              continue;
            for (int j : grid[((cy + dy + my) % my)*mx + (cx + dx + mx) % mx])
              if (j != i)
                candidates.emplace_back(box.min_image(seeds[j] - s).len2(), j);
          }
        std::sort(candidates.begin(), candidates.end());

        for (const auto& candidate : candidates)
        {
          const int j = candidate.second;
          const Vec d = box.min_image(seeds[j] - s);
          const double half = 0.5*d.len2();
          bool seen = false;
          for (const Corner& c : polygon)
            seen = seen || c.across == j;
          if (seen)
            continue;                                             // the same seed can turn up twice in a small box
          cut.clear();
          const std::size_t m = polygon.size();
          for (std::size_t k = 0; k < m; k++)
          {
            const Corner& p = polygon[k];
            const Corner& q = polygon[(k + 1) % m];
            const double hp = dot(p.r, d) - half, hq = dot(q.r, d) - half;
            if (hp <= 0.0)
              cut.push_back(p);
            if ((hp <= 0.0) != (hq <= 0.0))
            {
              const Vec x = p.r + (hp/(hp - hq))*(q.r - p.r);
              cut.push_back({x, hp <= 0.0 ? j : p.across});
            }
          }
          polygon.swap(cut);
        }
      }

      double area2 = 0.0;
      Vec moment;
      const std::size_t m = polygon.size();
      for (std::size_t k = 0; k < m; k++)
      {
        const Corner& before = polygon[(k + m - 1) % m];
        const Corner& p = polygon[k];
        const Vec q = polygon[(k + 1) % m].r;
        const double c = cross(p.r, q);
        area2 += c;
        moment += c*(p.r + q);
        std::array<int, 3> key = {i, before.across, p.across};
        std::sort(key.begin(), key.end());
        if (key[0] < 0 || key[0] == key[1] || key[1] == key[2])
          throw std::runtime_error("The box is too narrow for this number of cells.");
        auto found = corners.find(key);
        if (found == corners.end())
        {
          found = corners.emplace(key, std::make_pair(static_cast<int>(t.points.size()), 0)).first;
          t.points.push_back(box.wrap(s + p.r));
        }
        found->second.second++;
        t.polygons[i].push_back(found->second.first);
      }
      t.centroids[i] = box.wrap(s + (1.0/(3.0*area2))*moment);
    }

    for (const auto& corner : corners)
      if (corner.second.second != 3)
        throw std::runtime_error("The tessellation is not consistent.");
    return t;
  }

}
