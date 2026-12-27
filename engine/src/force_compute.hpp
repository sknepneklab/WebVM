// All force terms of the model, by name.
//
// Plays the part of AJM's force_compute.hpp (Rastko Sknepnek).

#pragma once

#include <map>
#include <memory>
#include <string>

#include "force.hpp"

namespace webvm
{

  class ForceCompute
  {
    public:

      explicit ForceCompute(Tissue& tissue) : _tissue{tissue} { }

      //! Switch a term on: "area", "perimeter", "margin", "propulsion", "nematic" or "repulsion".
      void add(const std::string& name);
      void remove(const std::string& name) { _forces.erase(name); }
      Force& get(const std::string& name);

      //! Active vertex model: what can act on the centres of cells does so from now on.
      void use_centres(bool centres);

      void compute();                                   //!< Forces on vertices (and centres), and tensions of edges
      void compute_stress();                            //!< Stress of every cell
      double energy(FH fh);
      double energy();
      void advance(double dt, RNG& rng);

    private:

      Tissue& _tissue;
      std::map<std::string, std::unique_ptr<Force>> _forces;
      bool _centres = false;
  };

}
