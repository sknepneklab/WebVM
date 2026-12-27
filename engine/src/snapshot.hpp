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
    std::vector<float> seeds;                         //!< The points that move if the centres of cells do (see centre_model.hpp), x, y per cell; empty otherwise

    void update_connectivity(Simulation& sim);
    void update_positions(Simulation& sim);

    //! One value per cell. Wounds get NaN if it has no meaning.
    /*! area, perimeter, shape, pressure, shear, energy, speed, sides;
     *  direction: that of the push, in degrees from the x axis;
     *  type: 0 passive, others active;
     *  myosin: mean over the sides of the cell, by length;
     *  alignment: how unequal the axis of the active stress is to the direction across it, 0 to 1;
     *  divergence, rotation: of the smooth flow, at the centre of the cell.
     */
    void cell_values(Simulation& sim, const std::string& name, std::vector<float>& out) const;

    //! x and y per cell: direction (in which it pushes itself) or velocity. Wounds get zero.
    /*! The velocity is that of the centre, averaged over the last few steps. */
    void cell_vectors(Simulation& sim, const std::string& name, std::vector<float>& out) const;

    //! The p-atic order of the shape of each cell, see order.hpp: real and imaginary part for p = 2, 3, 4, 5 and 6.
    /*! Wounds get NaN. With a radius above zero, in units of the cell radius, it is the average over a circle around the
     *  centre of the cell. */
    void order(Simulation& sim, double radius, std::vector<float>& out) const;

    //! One value per junction: length, tension or myosin (mean of its two sides; a side that faces no cell does not count).
    void junction_values(Simulation& sim, const std::string& name, std::vector<float>& out) const;

    //! Symmetric tensors as x, y, xx, xy, yy, one after the other.
    /*! stress; active (the active part of the stress); viscous (from wet friction, not part of the stress); strain (U in graner.hpp);
     *  and, averaged over time, rate (V) and rearrangement (P).
     *  With size = 0 there is one per cell. Otherwise the tissue is divided into
     *  squares of about this size and there is one for each square with at least
     *  two cells in it. Stresses are then averaged by area.
     */
    static void tensors(Simulation& sim, const std::string& name, double size, std::vector<float>& out);

    //! The smooth flow on a regular grid, as vx, vy per node, row by row; NaN outside the tissue.
    struct FlowGrid
    {
      int nx = 0, ny = 0;
      double x0 = 0.0, y0 = 0.0, dx = 1.0, dy = 1.0;       //!< First node, and the distance between nodes
      std::vector<float> v;
    };
    static void flow_grid(Simulation& sim, double spacing, double width, FlowGrid& out);

    //! Everything that another program needs to go on from here, in full precision.
    struct State
    {
      std::vector<double> r;                               //!< x, y per vertex. Vertices are counted without gaps here
      std::vector<std::uint8_t> fixed;                     //!< Per vertex
      std::vector<std::int32_t> kind, type;                //!< Per face: 0 cell, 1 wound, 2 outside
      std::vector<std::int32_t> start, vertices;           //!< As cell_start and cell_vertices
      std::vector<double> A0, P0, direction;               //!< Per face; the direction of the push as x, y
      std::vector<double> seed;                            //!< Per face, x and y of the point that moves; only if the centres of cells move
      std::vector<double> myosin;                          //!< Per side, in the order of vertices
    };
    static void state(Simulation& sim, State& out);

    double flow_width = 1.5;                               //!< Width of the average for divergence and rotation, in cell sizes
  };

}
