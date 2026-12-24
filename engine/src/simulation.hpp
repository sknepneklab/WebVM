// One tissue with its mechanics, dynamics and rules. This is what a program uses.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "builder.hpp"
#include "constraints.hpp"
#include "force_compute.hpp"
#include "integrator_brownian.hpp"
#include "rng.hpp"
#include "tissue.hpp"
#include "topology.hpp"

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
       *  between the two puts the tissue under pressure or tension.
       */
      void set_target(int type, double A0, double p0);

      //! Shortest junction before it flips and its length after the flip, in units of the mean cell size.
      void set_t1_lengths(double min_length, double new_length);

      //! Make up to n time steps. Returns the number made; if it is less than n, message() says why.
      int run(int n);
      const std::string& message() const { return _message; }

      //! Bring forces, tensions and stresses up to date with the positions.
      void refresh();

      // Cutting. On failure nothing changes and message() says why.
      bool ablate_junction(int edge);
      bool ablate_cells(const std::vector<int>& cells);
      bool fuse_cells(int edge);

      double time() const { return _time; }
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
      Constraints& constraints() { return _constraints; }
      Topology& topology() { return _topology; }
      RNG& rng() { return _rng; }

    private:

      void start();
      bool outline_crossed();

      Tissue _tissue;
      RNG _rng;
      ForceCompute _forces;
      IntegratorBrownian _integrator;
      Constraints _constraints;
      Topology _topology;
      double _time = 0.0;
      double _cell_size = 1.0;
      std::string _message;
  };

}
