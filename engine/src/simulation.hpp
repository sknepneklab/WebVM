// One tissue with its mechanics, dynamics and rules. This is what a program uses.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "builder.hpp"
#include "centre_model.hpp"
#include "constraints.hpp"
#include "driver.hpp"
#include "flow.hpp"
#include "force_compute.hpp"
#include "graner.hpp"
#include "growth.hpp"
#include "integrator_brownian.hpp"
#include "myosin.hpp"
#include "region.hpp"
#include "relaxer.hpp"
#include "rng.hpp"
#include "shear.hpp"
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

      //! What moves: the vertices (the vertex model), or the centres of the cells (the active vertex model, see centre_model.hpp).
      /*! A new tissue starts as a vertex model. A tissue can change from one to the other at any time. When the centres
       *  take over, cells become the Voronoi polygons of their centres, unless nothing has moved since the tissue was made.
       *  Throws if the tissue is open, sheared or wounded.
       *
       *  The friction is then that of a centre. A cell has two vertices on average, so centres with the same friction
       *  move twice as fast as a tissue of vertices if every cell pushes with the same force.
       */
      void move_centres(bool centres);
      const CentreModel& centre_model() const { return _centre_model; }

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

      //! Shear a periodic tissue from now on, or stop doing so; see shear.hpp. The strain stays when it stops.
      void set_shear(const Shear::Settings& settings);
      const Shear& shear() const { return _shear; }
      void measure_shear_again() { _shear.measure_again(); }

      //! What is known about the shear at the last moment that counts. In quasi-static shear that is the last state at rest.
      struct Sheared
      {
        double strain = 0.0;
        double rate = 0.0;                  //!< In quasi-static shear 1, because the strain is the clock
        SymTensor stress;                   //!< Mean over the cells by area, with that of wet friction
        double energy = 0.0;
        int iterations = 0;                 //!< Quasi-static: how many it took
        long given_up = 0;                  //!< Quasi-static: number of states that were not quite at rest
      };
      Sheared sheared();

      //! Make up to n time steps. Returns the number made; if it is less than n, message() says why.
      /*! In quasi-static shear these are n iterations towards rest, and the clock shows the strain instead of time. */
      int run(int n);
      const std::string& message() const { return _message; }

      //! Let the tissue come to rest at once, without letting time pass. False if it has not quite got there after so many iterations.
      /*! Only the forces between the cells count, not friction or noise. Junctions flip on the way if they get short. */
      bool relax(int most);
      Relaxer& relaxer() { return _relaxer; }

      //! Mean stress of the cells by area. Call refresh() first if anything has changed.
      SymTensor mean_stress();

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

      double time() const { return _time; }                //!< In quasi-static shear the clock goes with the strain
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

      //! The centres of all faces at some moment, by id.
      struct Centres
      {
        std::vector<Vec> r;
        double strain = 0.0;
      };

      void start(std::uint32_t seed);
      bool only_vertices(const char* what);
      void remove_shrunken_cells();
      Centres centres();
      void measure_velocities(const Centres& before, double time);
      void flip_and_close(bool driven);
      void fill_junctions();
      int run_quasistatic(int n);
      void begin_relaxing();
      void relax_once();
      void stop_cells();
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
      CentreModel _centre_model;
      JunctionDriver _driver;
      Growth _growth;
      Myosin _myosin;
      Flow _flow;
      Graner _graner;
      Shear _shear;
      Relaxer _relaxer;
      Sheared _rest;                     //!< The last state at rest in quasi-static shear
      Centres _rest_centres;
      bool _relaxing = false;            //!< Is it on the way from one state at rest to the next?
      std::vector<Target> _targets;      //!< By cell type
      int _most_type = 0;                //!< Highest cell type in use
      double _time = 0.0;
      long _steps = 0;
      double _cell_size = 1.0;
      std::string _message;
  };

}
