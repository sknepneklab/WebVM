// Voronoi tessellation of points in a periodic rectangular box.

#pragma once

#include <vector>

#include "vec.hpp"

namespace webvm
{

  struct Tessellation
  {
    std::vector<Vec> points;                  //!< Corners of the polygons
    std::vector<std::vector<int>> polygons;   //!< One per seed, in the same order, counter-clockwise
    std::vector<Vec> centroids;               //!< One per seed
  };

  //! Seeds must lie in [-lx/2, lx/2) x [-ly/2, ly/2). There must be at least 16 of them.
  Tessellation voronoi(const std::vector<Vec>& seeds, double lx, double ly);

}
