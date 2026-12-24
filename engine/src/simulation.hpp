// One tissue with its mechanics, dynamics and rules. This is what a program uses.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "builder.hpp"
#include "constraints.hpp"
#include "driver.hpp"
#include "flow.hpp"
#include "force_compute.hpp"
#include "graner.hpp"
#include "growth.hpp"
#include "integrator_brownian.hpp"
#include "myosin.hpp"
#include "region.hpp"
#include "rng.hpp"
#include "tissue.hpp"
#include "topology.hpp"
#include "wet_friction.hpp"

namespace webvm
{

  class Simulation
  {
    public:

      Simulation();
      Simulation(const Simulation&) = delete;
      Simulation& operator=(const Simulation&) = delete;

      // Making a tissue. Preferred areas start at the mean cell area.
      void create_periodic(const TissueSpec& spec, std::uint32_t seed);
      void create_open(const TissueSpec& spec, std::uint32_t seed);
      void create(const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons, const Box& box, std::uint32_t seed);

      //! Preferred area A0 and target shape index p0 = P0/sqrt(A0) of a cell type.
      /*! A0 is independent of the area the cells actually have. A mismatch
       *  between the two puts the tissue under pressure or tension. Cells that have
       *  grown, divided or fused have a multiple of these values. As with every other
       *  parameter, types without a value of their own use that of type 0.
       */
      void set_target(int type, double A0, double p0);

      //! Change the type of cells. All cells start as type 0. Cells of any other type count as active.
      void set_type(const std::vector<int>& cells, int type);

      //! Hold the outline of an open tissue in place, or let it go.
      /*! Every vertex on the outline is held at its present position. Where cells
       *  are cut away later, the new piece of the outline is free.
       */
      void hold_outline(bool held);

      //! Give all junctions the myosin with which a run starts.
      void start_myosin(Myosin::Start how);

      //! Shortest junction before it flips and its length after the flip, in units of the mean cell size.
      void set_t1_lengths(double min_length, double new_length);

      //! Make up to n time steps. Returns the number made; if it is less than n, message() says why.
      int run(int n);
      const std::string& message() const { return _message; }

      //! Bring forces, tensions and stresses up to date with the positions.
      void refresh();

      // Changes made by hand; see Topology. They return false if nothing changed, and message() says why.
      // If only a part of what was asked for could be done, they return true, and message() is not empty.
      bool ablate_junction(int edge);
      bool ablate_cells(const std::vector<int>& cells);
      bool remove_cells(const std::vector<int>& cells);
      bool fuse_cells(const std::vector<int>& cells);
      bool fuse_across(int edge);

      //! Divide cells across their long axes. If grow is set, both daughters then grow to the size of the parent.
      bool divide_cells(const std::vector<int>& cells, bool grow = false);
      //! Divide a cell along a line.
      bool divide_cell(int cell, const Vec& through, const Vec& direction, bool grow = false);

      //! Let the preferred area of cells change by a factor, at the rate set in growth().
      bool resize_cells(const std::vector<int>& cells, double factor);

      //! Attach a cell of normal size to a junction at the edge of an open tissue.
      bool add_cell(int edge);

      //! Push a junction through a T1 at the given speed, in cell sizes per unit time. It happens while the simulation runs.
      bool drive_junction(int edge, double speed);

      double time() const { return _time; }
      long steps() const { return _steps; }
      double cell_size() const { return _cell_size; }     //!< Square root of the mean cell area at the start
      double mean_area();                                 //!< Mean cell area now
      int num_cells();
      int num_wounds();

      //! Cells and wounds whose boundary crosses itself, or cells turned inside out.
      /*! Nothing in the energy forbids this. It happens if cells are much too
       *  soft, that is if P0/sqrt(mean area) is far above 3.8, and shows that
       *  the model is being used outside its range.
       */
      int num_folded();

      Tissue& tissue() { return _tissue; }
      ForceCompute& forces() { return _forces; }
      IntegratorBrownian& integrator() { return _integrator; }
      WetFriction& wet() { return _wet; }
      Constraints& constraints() { return _constraints; }
      Topology& topology() { return _topology; }
      JunctionDriver& driver() { return _driver; }
      Growth& growth() { return _growth; }
      Myosin& myosin() { return _myosin; }
      Flow& flow() { return _flow; }
      Graner& graner() { return _graner; }
      RNG& rng() { return _rng; }

    private:

      struct Target
      {
        double A0 = 1.0, p0 = 3.7;
      };

      void start(std::uint32_t seed);
      void measure_velocities(const std::vector<Vec>& before, double time);
      bool has_myosin() const;
      const Target& target(int type) const;
      void set_preferred(FH cell);
      void start_daughter(FH cell, double goal, bool grow);
      bool changed(bool ok);
      bool outline_crossed();

      Tissue _tissue;
      RNG _rng;
      ForceCompute _forces;
      IntegratorBrownian _integrator;
      WetFriction _wet;
      Constraints _constraints;
      Topology _topology;
      JunctionDriver _driver;
      Growth _growth;
      Myosin _myosin;
      Flow _flow;
      Graner _graner;
      std::vector<Target> _targets;      //!< By cell type
      int _most_type = 0;                //!< Highest cell type in use
      double _time = 0.0;
      long _steps = 0;
      double _cell_size = 1.0;
      std::string _message;
  };

}
