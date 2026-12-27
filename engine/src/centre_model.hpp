// The Active Vertex Model, also known as the self-propelled Voronoi model.
//
// D. L. Barton, S. Henkes, C. J. Weijer and R. Sknepnek, PLoS Comput. Biol. 13,
// e1005569 (2017); D. Bi, X. Yang, M. C. Marchetti and M. L. Manning, Phys. Rev.
// X 6, 021011 (2016). Written from the equations. It contains no code of SAMoS.
//
// Here the centres of the cells move, not the vertices. A cell is everything
// that is closer to its centre than to any other (its Voronoi polygon), so a
// vertex is the centre of the circle through the centres of its three cells.
// Everything else is that of the vertex model: the same mesh, energy, tensions
// and stresses. The forces on the vertices are carried over to the centres
// with the chain rule,
//
//   F_i = sum_v (dr_v/dr_i)^T f_v .
//
// Cells change neighbours by themselves. When the circle through three centres
// comes to contain a fourth one, the junction between them has reached the
// length zero, and it flips. If the centres have moved so far in one step that
// flips cannot repair the contacts, these are worked out from scratch.
//
// Only for periodic tissues whose box is not sheared.

#pragma once

#include <string>
#include <vector>

#include "rng.hpp"
#include "topology.hpp"
#include "tissue.hpp"

namespace webvm
{

  class CentreModel
  {
    public:

      CentreModel(Tissue& tissue, Topology& topology) : _tissue{tissue}, _topology{topology} { }

      bool enabled = false;

      //! Take over a tissue. Cells that are not the Voronoi polygons of their centres already become those of their centroids.
      /*! Throws if this is impossible. Nothing has changed then. */
      void start();

      //! Carry the forces on the vertices over to the centres, on top of what already acts there.
      void gather();

      //! A time step in which the forces, as they are now, move no centre further than this. At most dt.
      /*! Two centres can come so close that the force on them is far stronger than anywhere else; see ForceRepulsion. If it
       *  takes less than a hundredth of dt, that is what is returned, and step() has to decide. */
      double time_step(double friction, double dt, double furthest);

      //! Move every centre with the forces on them, zeta dr/dt = F + noise, and let the vertices follow.
      /*! As with the vertices, nothing moves if something is wrong, and the reason is returned. */
      std::string step(double friction, double temperature, double dt, double max_move, RNG& rng);

      //! Move the centres by the given time times their velocities, as they are stored in the cells.
      /*! False if there are no Voronoi polygons there, because two centres are at the same point. Nothing has moved then. */
      bool move(double time);

      //! After a cell has divided: the centres of the two parts are their centroids.
      void divided(const std::vector<FH>& parts);

      //! Take cells away. Their neighbours fill the gap at once.
      void remove(const std::vector<FH>& cells);

      long rebuilt() const { return _rebuilt; }          //!< How often the contacts were worked out from scratch since start()

    private:

      struct Corner
      {
        FH cell[3];                                      //!< Counter-clockwise
        Vec d[3];                                        //!< Their centres, seen from the first one
        double twice_area = 0.0;                         //!< Of the triangle, times two
        Vec centre() const;                              //!< Of the circle through the three
      };
      Corner corner(VH vh);
      void place(VH vh);
      bool is_voronoi();
      bool flip();
      void follow();
      void rebuild(const std::vector<FH>& cells);
      std::vector<FH> all();

      Tissue& _tissue;
      Topology& _topology;
      std::vector<Vec> _before;
      long _rebuilt = 0;
  };

}
