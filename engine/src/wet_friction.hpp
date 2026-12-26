// Wet friction: cells that rub against each other instead of only against a surface.
//
// Follows AJM's integrator_rel_velocity_wet and the "rayleigh" stress in its
// wet_stress.cpp (Rastko Sknepnek). The velocities v of the vertices solve
//
//    D v = F,
//
// where F are the forces on the vertices. The matrix D collects four kinds of
// friction, each proportional to a difference of velocities:
//
//    surface   gamma v_i                    on every vertex; the friction of the dry model
//    contact   zeta_c (V_c - V_d)           between two cells that share a junction
//    side      zeta_s (v_i - v_j)           between the two ends of a junction
//    shape     eta/n_c (v_i - V_c)          between a vertex and its cell
//
// V_c is the mean velocity of the n_c vertices of cell c. A junction between
// cells of different types has the mean coefficient of the two, and one next
// to the outside the mean over the cells at its two ends.
//
// If nothing holds the tissue (no friction with the surface and no vertex that
// is kept in place), D says nothing about how the tissue moves as a whole. The
// mean velocity of its vertices is then zero, and a net force has no effect.
//
// If the periodic box is sheared at the rate g, the vertices move with g y e_x
// on top of v. Friction with the surface does not see this, because the surface
// deforms with the box. The other three see it: to every difference of two
// velocities comes g times the distance along y. The shear then also pushes on
// the vertices, unless they form a regular lattice. As in AJM.
//
// This is solved with conjugate gradients, and the preconditioner is a sparse
// factorisation of D that is almost exact. D depends on who touches whom but not
// on positions, so the factors can be kept until the connectivity changes. A T1
// changes D only near one junction, and the old factors still do well. They are
// renewed when that gets slower than starting afresh.

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "force.hpp"
#include "tissue.hpp"

namespace webvm
{

  class WetFriction
  {
    public:

      WetFriction();
      ~WetFriction();

      bool enabled = false;
      double tolerance = 1e-10;      //!< Largest error of the solution, |D v - F|/|F|

      //! Set "contact", "side" or "shape" for a cell type.
      void set(const std::string& name, int type, double value);
      double get(const std::string& name, int type) const;

      //! Find the velocities that belong to the forces stored on the vertices, and store them there.
      /*! The version tells whether the connectivity has changed. Returns the reason if there is no solution. */
      std::string solve(Tissue& tissue, double surface, std::uint32_t version, double shear_rate = 0.0);

      //! Call after vertices have been fixed or let go.
      void reset() { _known = false; }

      //! Work out the viscous stress of every cell from the velocities of the vertices; zero if switched off.
      /*! Derivative of half the dissipated power with respect to a common velocity
       *  gradient, divided by the area. A junction gives half of its share to
       *  each of its two cells. Friction with the surface does not count. As in
       *  AJM's "rayleigh", but only the symmetric part, which is all that the myosin feels.
       */
      void add_stress(Tissue& tissue, double shear_rate = 0.0) const;

      //! Power lost to friction at the present velocities, without what a shear of the box adds.
      double power(Tissue& tissue, double surface);

      // How the solver is doing
      long factorisations() const { return _factorisations; }
      long iterations() const { return _iterations; }

    private:

      struct Network;
      struct Solver;

      void build(Tissue& tissue, double surface);
      std::string check() const;

      TypeParam _contact{1.0}, _side{0.0}, _shape{0.1};
      std::unique_ptr<Network> _network;
      std::unique_ptr<Solver> _solver;
      std::string _problem;
      double _surface = -1.0;
      std::uint32_t _version = 0;
      bool _known = false;
      long _factorisations = 0, _iterations = 0;
  };

}
