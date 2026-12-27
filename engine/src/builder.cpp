#include "builder.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "box.hpp"
#include "voronoi.hpp"

namespace webvm
{

  namespace
  {
    constexpr int max_cells = 20000;

    struct Seeds
    {
      std::vector<Vec> r;
      double lx = 0.0, ly = 0.0;
    };

    void validate(const TissueSpec& spec)
    {
      if (spec.cells < 7 || spec.cells > max_cells)
        throw std::invalid_argument("The number of cells must be between 7 and 20000.");
      if (!(spec.cell_area > 0.0) || !std::isfinite(spec.cell_area))
        throw std::invalid_argument("The cell area must be positive.");
      if (!(spec.aspect >= 0.2 && spec.aspect <= 5.0))
        throw std::invalid_argument("The aspect ratio must be between 0.2 and 5.");
      if (spec.relax < 0 || spec.relax > 1000)
        throw std::invalid_argument("The number of relaxation steps must be between 0 and 1000.");
    }

    //! Triangular lattice of seeds, whose Voronoi cells are regular hexagons of the given area.
    Seeds hexagonal(double cells, double area, double aspect)
    {
      const double a = std::sqrt(2.0*area/std::sqrt(3.0));        // distance between seeds
      const double b = 0.5*std::sqrt(3.0)*a;                      // distance between rows
      const int ny = 2*std::max(2, static_cast<int>(std::lround(0.5*std::sqrt(cells*area/aspect)/b)));
      const int nx = std::max(4, static_cast<int>(std::lround(cells/ny)));
      Seeds s;
      s.lx = nx*a;
      s.ly = ny*b;
      for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++)
          s.r.emplace_back((i + 0.25 + 0.5*(j % 2))*a - 0.5*s.lx, (j + 0.5)*b - 0.5*s.ly);
      return s;
    }

    Seeds random_once(int cells, double area, double aspect, int relax, RNG& rng)
    {
      Seeds s;
      s.lx = std::sqrt(cells*area*aspect);
      s.ly = std::sqrt(cells*area/aspect);
      // Seeds keep a minimum distance. Fully independent ones form clusters and voids, and in a small
      // tissue a cell then easily becomes its own neighbour across the box.
      const Box box(s.lx, s.ly);
      const double apart2 = 0.36*area;
      for (int tries = 0; static_cast<int>(s.r.size()) < cells; tries++)
      {
        const double x = rng.drnd(), y = rng.drnd();
        const Vec r((x - 0.5)*s.lx, (y - 0.5)*s.ly);
        bool free = true;
        if (tries < 200*cells)
          for (std::size_t i = 0; free && i < s.r.size(); i++)
            free = box.min_image(s.r[i] - r).len2() > apart2;
        if (free)
          s.r.push_back(r);
      }
      for (int k = 0; k < relax; k++)
        s.r = voronoi(s.r, s.lx, s.ly).centroids;
      voronoi(s.r, s.lx, s.ly);                  // throws if the seeds are not usable
      return s;
    }

    //! In the smallest boxes about one set of seeds in a hundred gives cells that meet twice; draw again.
    Seeds random(int cells, double area, double aspect, int relax, RNG& rng)
    {
      for (int tries = 1; ; tries++)
        try
        {
          return random_once(cells, area, aspect, relax, rng);
        }
        catch (const std::runtime_error&)
        {
          if (tries == 20)
            throw;
        }
    }
  }

  void build_periodic(Tissue& tissue, const TissueSpec& spec, RNG& rng)
  {
    validate(spec);
    // In a narrower box a cell can meet the same neighbour on two sides.
    if (spec.cells < 25.0*std::max(spec.aspect, 1.0/spec.aspect))
      throw std::invalid_argument("A periodic box must be at least five cells wide in both directions.");
    const Seeds s = spec.lattice == Lattice::Hexagonal ? hexagonal(spec.cells, spec.cell_area, spec.aspect)
                                                       : random(spec.cells, spec.cell_area, spec.aspect, spec.relax, rng);
    const Tessellation t = voronoi(s.r, s.lx, s.ly);
    tissue.build(t.points, t.polygons, Box(s.lx, s.ly));
    for (FH fh : tissue.faces())
      fh->data().centre = s.r[fh.idx()];
  }

  void build_open(Tissue& tissue, const TissueSpec& spec, RNG& rng)
  {
    validate(spec);
    const bool disc = spec.shape == Shape::Disc;
    const double aspect = disc ? 1.0 : spec.aspect;

    // A periodic tissue large enough to leave a rim several cells wide around the patch.
    const double size = std::sqrt(static_cast<double>(spec.cells)), stretch = disc ? 2.0/std::sqrt(M_PI) : 1.0;
    const double wx = stretch*size*std::sqrt(aspect) + 8.0, wy = stretch*size/std::sqrt(aspect) + 8.0;
    const Seeds s = spec.lattice == Lattice::Hexagonal ? hexagonal(wx*wy, spec.cell_area, wx/wy)
                                                       : random(static_cast<int>(wx*wy), spec.cell_area, wx/wy, spec.relax, rng);
    const Tessellation t = voronoi(s.r, s.lx, s.ly);

    // Keep the seeds closest to the centre, in the plain distance for a disc and in the scaled maximum norm
    // for a rectangle. From any seed that is left out one can walk outwards through others that are left
    // out as well, so the patch never has a hole.
    std::vector<std::pair<double, int>> order;
    for (int i = 0; i < static_cast<int>(s.r.size()); i++)
    {
      const Vec r = s.r[i];
      order.emplace_back(disc ? r.len() : std::max(std::fabs(r.x)/std::sqrt(aspect), std::fabs(r.y)*std::sqrt(aspect)), i);
    }
    std::sort(order.begin(), order.end());
    order.resize(spec.cells);

    std::vector<int> new_index(t.points.size(), -1);
    std::vector<Vec> points;
    std::vector<std::vector<int>> polygons;
    for (const auto& entry : order)
    {
      std::vector<int> polygon;
      for (int p : t.polygons[entry.second])
      {
        if (new_index[p] < 0)
        {
          new_index[p] = static_cast<int>(points.size());
          points.push_back(t.points[p]);
        }
        polygon.push_back(new_index[p]);
      }
      polygons.push_back(polygon);
    }

    // Set the mean cell area exactly.
    double area = 0.0;
    for (const auto& polygon : polygons)
      for (std::size_t k = 0; k < polygon.size(); k++)
        area += 0.5*cross(points[polygon[k]], points[polygon[(k + 1) % polygon.size()]]);
    const double scale = std::sqrt(spec.cells*spec.cell_area/area);
    for (Vec& r : points)
      r *= scale;
    tissue.build(points, polygons, Box());
  }

}
