// The state of a tissue as flat arrays, ready to be drawn.
//
// Positions change in every frame. Connectivity is written again only if
// Topology::version() has changed. Cells and junctions are listed without
// gaps; cell_id and junction_id translate a place in the list into the id that
// the functions of Simulation expect.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "simulation.hpp"

namespace webvm
{

  struct Snapshot
  {
    // Connectivity. "Cells" here includes wounds, but not the outside.
    std::vector<std::int32_t> cell_id;
    std::vector<std::uint8_t> cell_kind;              //!< 0 cell, 1 wound
    std::vector<std::uint8_t> cell_leaving;           //!< 1 if the cell is being removed
    std::vector<std::int32_t> cell_type;
    std::vector<std::int32_t> cell_start;             //!< Where a cell starts in cell_vertices; one more entry than cells
    std::vector<std::int32_t> cell_vertices;
    std::vector<std::int32_t> junction_id;
    std::vector<std::int32_t> junction_vertices;      //!< Two per junction
    std::vector<std::int32_t> junction_cells;         //!< Two per junction, places in the cell list; -1 is the outside

    std::vector<float> positions;                     //!< x, y of every vertex id; ids no longer in use keep their last place
    std::vector<float> centres;                       //!< x, y per cell

    void update_connectivity(Simulation& sim);
    void update_positions(Simulation& sim);

    //! One value per cell: area, perimeter, shape, pressure, shear, energy, speed, direction or sides. Wounds get NaN if it has no meaning.
    /*! direction is that of the push, in degrees from the x axis. */
    void cell_values(Simulation& sim, const std::string& name, std::vector<float>& out) const;

    //! x and y per cell: direction (in which it pushes itself) or velocity. Wounds get zero.
    /*! The velocity is that of the centre, averaged over the last few steps. */
    void cell_vectors(Simulation& sim, const std::string& name, std::vector<float>& out) const;

    //! One value per junction: length or tension.
    void junction_values(Simulation& sim, const std::string& name, std::vector<float>& out) const;
  };

}
