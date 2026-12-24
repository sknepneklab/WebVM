// Data carried by the elements of the mesh.
//
// Follows AJM's property.hpp (Rastko Sknepnek), reduced to what WebVM uses.

#pragma once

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

      //! Unit vector along l; zero if the two ends coincide.
      Vec direction() const { return len > 0.0 ? (1.0/len)*l : Vec(); }
    };

    struct EdgeProperty
    {
      double tension = 0.0;   //!< Total tension, positive if the junction pulls its ends together
      std::uint32_t lost_a = 0, lost_b = 0;   //!< The two cells (uid) that lost contact in its last flip
    };

    struct FaceProperty
    {
      int type = 0;           //!< Cell type, an index into the per-type parameters of each force
      double A0 = 1.0;        //!< Preferred area
      double P0 = 0.0;        //!< Preferred perimeter
      int size = 1;           //!< How many cells it was made of. More than one if cells have fused
      double shared = 0.0;    //!< Preferred perimeter lost when they fused
      double area = 0.0;      //!< Signed area (set by Mesh::update_geometry)
      double perim = 0.0;     //!< Perimeter (set by Mesh::update_geometry)
      Vec rc;                 //!< Centroid, inside the box (set by Mesh::update_geometry)
      SymTensor stress;       //!< Cell stress, positive if tensile
    };
  };

}
