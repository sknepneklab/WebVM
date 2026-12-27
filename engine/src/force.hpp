// Interface of all force terms.
//
// Plays the part of AJM's force.hpp (Rastko Sknepnek). To add a term to the
// model, derive a class from Force and register it in force_compute.cpp.
//
// Sign conventions, the same for every term:
//  - tension is positive if the junction pulls its two ends together;
//  - stress is positive if tensile.

#pragma once

#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "rng.hpp"
#include "tissue.hpp"

namespace webvm
{

  //! A parameter with one value per cell type. Types without a value of their own use that of type 0.
  class TypeParam
  {
    public:

      explicit TypeParam(double value = 0.0) : _value(1, value) { }
      double operator[](int type) const { return type < static_cast<int>(_value.size()) ? _value[type] : _value[0]; }
      void set(int type, double value)
      {
        if (type >= static_cast<int>(_value.size()))
          _value.resize(type + 1, _value[0]);
        _value[type] = value;
      }

    private:

      std::vector<double> _value;
  };

  class Force
  {
    public:

      Force() = default;
      Force(const Force&) = delete;
      Force& operator=(const Force&) = delete;
      virtual ~Force() = default;

      //! Work out what depends on whole cells. Called before add_forces and add_stress, once the geometry is up to date.
      virtual void prepare(Tissue&) { }

      //! Add what acts along one junction to the forces on its two ends and to its tension.
      /*! As in AJM, the force on a vertex is a sum over the junctions that meet
       *  there. Here both ends of a junction are dealt with at once.
       */
      virtual void add_forces(EH eh) = 0;

      //! In the active vertex model a term can act on the centres of cells instead. Then this returns true, and adds the forces.
      virtual bool add_centre_forces(Tissue&) { return false; }
      bool centres = false;                              //!< Is it the active vertex model? Set by ForceCompute

      //! Add this term to the stress of every cell.
      virtual void add_stress(Tissue& tissue) = 0;

      //! Energy of one cell. Zero for terms that do not derive from an energy.
      virtual double energy(Tissue& tissue, FH fh) = 0;

      //! Advance the term's own variables, for example polarity or myosin.
      virtual void advance(Tissue&, double /*dt*/, RNG&) { }

      void set(const std::string& name, int type, double value);
      double get(const std::string& name, int type) const;

    protected:

      //! Make a parameter reachable by name. To be called in the constructor of the derived class.
      void declare(const std::string& name, TypeParam& param) { _params[name] = &param; }

    private:

      std::map<std::string, TypeParam*> _params;
  };

}
