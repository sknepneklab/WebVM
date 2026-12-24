// Vertices, half-edges, edges and faces.
//
// Derived from AJM's types.hpp (Rastko Sknepnek). The classes and the way they
// refer to each other are AJM's. What changed is the storage: AJM keeps them
// in linked lists and uses list iterators as handles; here they sit in
// contiguous arrays and a handle is an index into one of them. Algorithms
// written with handles, such as he->pair()->next(), look the same.
//
// A handle stays valid when its array grows. A C++ reference does not, so
// never keep one across a call that can add elements.

#pragma once

#include <cstdint>
#include <vector>

#include "vec.hpp"

namespace webvm
{

  template<typename T>
  class Handle
  {
    public:

      Handle() = default;
      Handle(std::vector<T>* pool, int idx) : _pool{pool}, _idx{idx} { }

      T* operator->() const { return _pool->data() + _idx; }
      T& operator*() const { return (*_pool)[_idx]; }

      int idx() const { return _idx; }
      bool valid() const { return _pool != nullptr && _idx >= 0 && _idx < static_cast<int>(_pool->size()); }

      bool operator==(const Handle& h) const { return _idx == h._idx; }
      bool operator!=(const Handle& h) const { return _idx != h._idx; }

    private:

      std::vector<T>* _pool = nullptr;
      int _idx = -1;
  };

  template<typename Property> class HalfEdge;
  template<typename Property> class Vertex;
  template<typename Property> class Edge;
  template<typename Property> class Face;

  template<typename Property> using HEHandle     = Handle<HalfEdge<Property>>;
  template<typename Property> using VertexHandle = Handle<Vertex<Property>>;
  template<typename Property> using EdgeHandle   = Handle<Edge<Property>>;
  template<typename Property> using FaceHandle   = Handle<Face<Property>>;

  //! What a face stands for.
  /*! AJM has one flag, "outer", and sets it from the sign of the area, so a
   *  cell that turned inside out silently became part of the outside. Here the
   *  kind is stated explicitly and changes only when the topology changes.
   */
  enum class FaceKind : std::uint8_t
  {
    Cell,      //!< A cell. The only kind that carries area and perimeter energy.
    Wound,     //!< A hole made by ablation. It has no energy of its own and can close.
    Outside    //!< Everything beyond the outline of an open tissue. T1s never touch it.
  };

  template<typename Property>
  class HalfEdge
  {
    public:

      typename Property::HEProperty& data() { return _property; }

      VertexHandle<Property>& from() { return _from; }
      VertexHandle<Property>& to() { return _to; }
      EdgeHandle<Property>& edge() { return _edge; }
      FaceHandle<Property>& face() { return _face; }     //!< The face on the left when looking along the half-edge
      HEHandle<Property>& pair() { return _pair; }
      HEHandle<Property>& next() { return _next; }
      HEHandle<Property>& prev() { return _prev; }

      int id = -1;
      bool erased = false;

    private:

      typename Property::HEProperty _property;
      VertexHandle<Property> _from;
      VertexHandle<Property> _to;
      EdgeHandle<Property> _edge;
      FaceHandle<Property> _face;
      HEHandle<Property> _pair;
      HEHandle<Property> _next;
      HEHandle<Property> _prev;
  };

  template<typename Property>
  class Vertex
  {
    public:

      typename Property::VertexProperty& data() { return _property; }
      HEHandle<Property>& he() { return _he; }           //!< One of the outgoing half-edges

      Vec r;
      int id = -1;
      bool erased = false;
      bool fixed = false;                                //!< A fixed vertex does not move and takes no part in T1s

    private:

      typename Property::VertexProperty _property;
      HEHandle<Property> _he;
  };

  template<typename Property>
  class Edge
  {
    public:

      typename Property::EdgeProperty& data() { return _property; }
      HEHandle<Property>& he() { return _he; }

      int id = -1;
      std::uint32_t uid = 0;                             //!< Never reused, unlike id
      bool erased = false;

    private:

      typename Property::EdgeProperty _property;
      HEHandle<Property> _he;
  };

  template<typename Property>
  class Face
  {
    public:

      typename Property::FaceProperty& data() { return _property; }
      HEHandle<Property>& he() { return _he; }

      bool is_cell() const { return kind == FaceKind::Cell; }
      bool is_wound() const { return kind == FaceKind::Wound; }
      bool is_outside() const { return kind == FaceKind::Outside; }

      int id = -1;
      std::uint32_t uid = 0;                             //!< Never reused, unlike id
      int nsides = 0;
      FaceKind kind = FaceKind::Cell;
      bool erased = false;

    private:

      typename Property::FaceProperty _property;
      HEHandle<Property> _he;
  };

}
