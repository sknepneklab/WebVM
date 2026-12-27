// Data carried by the elements of the mesh.
//
// Follows AJM's property.hpp (Rastko Sknepnek), reduced to what WebVM uses.

#pragma once

#include <algorithm>
#include <cstdint>

#include "vec.hpp"

namespace webvm
{

  struct Property
  {
    struct VertexProperty
    {
      Vec force;
      Vec vel;
    };

    struct HEProperty
    {
      Vec l;                  //!< From one end to the other, nearest periodic image (set by Mesh::update_geometry)
      double len = 0.0;       //!< Length of l

      //! Myosin on this cell's own side of the junction. Negative if it still has to be given a value; see Myosin.
      double myo = -1.0;

      // What the mesh does with it when the connectivity changes
      void renew() { myo = -1.0; }                     //!< The side now belongs to another cell
      void join(const HEProperty& other)               //!< Two sides become one: mean by length
      {
        if (myo < 0.0 || other.myo < 0.0)
          myo = std::max(myo, other.myo);
        else if (len + other.len > 0.0)
          myo = (len*myo + other.len*other.myo)/(len + other.len);
      }

      //! Unit vector along l; zero if the two ends coincide.
      Vec direction() const { return len > 0.0 ? (1.0/len)*l : Vec(); }
    };

    struct EdgeProperty
    {
      double tension = 0.0;   //!< Total tension, positive if the junction pulls its ends together
    int flips = 0;          //!< How often it has flipped since Topology::limit_flips()
      std::uint32_t lost_a = 0, lost_b = 0;   //!< The two cells (uid) that lost contact in its last flip
    };

    struct FaceProperty
    {
      int type = 0;           //!< Cell type, an index into the per-type parameters of each force
      double A0 = 1.0;        //!< Preferred area
      double P0 = 0.0;        //!< Preferred perimeter

      // A0 and P0 follow from the values of the cell type and from how large the cell is meant to be:
      // A0 = size*A0(type), P0 = girth*p0(type)*sqrt(A0(type)) - shared. See Simulation::set_preferred.
      double size = 1.0;      //!< Preferred area in units of that of its type
      double girth = 1.0;     //!< The same for the perimeter: sqrt(size), or more if it was made by fusing cells
      double shared = 0.0;    //!< Preferred perimeter lost when cells fused
      double goal = 1.0;      //!< Size it is growing or shrinking to
      bool leaving = false;   //!< It is being removed: it shrinks until its neighbours close the gap

      Vec n{1.0, 0.0};        //!< Direction in which it pushes itself, a unit vector
      Vec vel;                //!< Velocity of the centre, averaged over the last few steps
      Vec flow;               //!< The same, averaged over a longer time; see Flow
      SymTensor Q;            //!< Axis and strength of alignment of the active stress; see ForceNematic

      double area = 0.0;      //!< Signed area (set by Mesh::update_geometry)
      double perim = 0.0;     //!< Perimeter (set by Mesh::update_geometry)
      Vec rc;                 //!< Centroid, inside the box (set by Mesh::update_geometry)
      Vec centre;             //!< What moves in the active vertex model; see CentreModel. Not the centroid
      Vec force;              //!< Force on it
      SymTensor stress;       //!< Cell stress, positive if tensile
      SymTensor viscous;      //!< Stress from friction between and inside cells, not part of the above; see WetFriction
    };
  };

}
