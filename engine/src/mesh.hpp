// Half-edge mesh of a tissue.
//
// Derived from AJM's mesh.hpp (Rastko Sknepnek). The connectivity, the T1 and
// the geometry follow AJM. The differences are listed in notes/ajm-differences.md.
//
// Rules every operation keeps:
//  - a face is bounded by one closed loop of half-edges, counter-clockwise;
//  - every edge has two half-edges, each belonging to a live face;
//  - a vertex has at least two edges. It has two only on the outline of an
//    open tissue, on the margin of a wound, or after two cells were fused;
//  - V - E + F does not change (0 if periodic, 2 for an open tissue
//    including its outside face).

#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "box.hpp"
#include "circulators.hpp"
#include "types.hpp"

namespace webvm
{

  enum class T1Result
  {
    Done,
    Fixed,           //!< One end is a fixed vertex
    Outline,         //!< One end lies on the outline of an open tissue
    NotThreefold,    //!< One end does not have exactly three edges
    Triangle,        //!< A face next to the edge has only three corners
    Neighbours       //!< The two faces that would meet already share an edge, or are the same face
  };

  template<typename Property>
  class Mesh
  {
    public:

      using HE = HEHandle<Property>;
      using VH = VertexHandle<Property>;
      using EH = EdgeHandle<Property>;
      using FH = FaceHandle<Property>;

      Mesh() = default;
      // Handles point into the arrays of one mesh, so a plain copy would refer to the original.
      Mesh(const Mesh&) = delete;
      Mesh& operator=(const Mesh&) = delete;

      //! Build the mesh from vertex positions and counter-clockwise polygons.
      void build(const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons, const Box& box);

      const Box& box() const { return _box; }

      LiveRange<Vertex<Property>> vertices() { return LiveRange<Vertex<Property>>(_vertices); }
      LiveRange<Edge<Property>> edges() { return LiveRange<Edge<Property>>(_edges); }
      LiveRange<Face<Property>> faces() { return LiveRange<Face<Property>>(_faces); }
      FaceCirculator<Property> around(FH fh) { return FaceCirculator<Property>(fh); }
      VertexCirculator<Property> around(VH vh) { return VertexCirculator<Property>(vh); }

      VH vertex(int id) { return VH(&_vertices, id); }
      EH edge(int id) { return EH(&_edges, id); }
      FH face(int id) { return FH(&_faces, id); }

      int num_vertices() const { return static_cast<int>(_vertices.size()) - _erased_vertices; }
      int num_edges() const { return static_cast<int>(_edges.size()) - _erased_edges; }
      int num_faces() const { return static_cast<int>(_faces.size()) - _erased_faces; }

      // Local queries. They are worked out from the connectivity each time, so they cannot go stale.
      int coordination(VH vh);
      int corners(FH fh);
      bool on_outline(VH vh);
      bool on_outline(FH fh);
      bool share_edge(FH a, FH b);

      // Changes of connectivity
      T1Result can_T1(EH eh);
      T1Result T1(EH eh, double new_length);

      bool can_dissolve(VH vh);
      bool dissolve(VH vh);
      bool can_remove_triangle(FH fh);
      bool remove_triangle(FH fh);
      FH merge(const std::vector<FH>& region, FaceKind kind, std::string& reason);
      VH insert_vertex(HE he, double s);
      FH connect(HE a, HE b);
      int rewire(const std::vector<FH>& cells, const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons);

      // Geometry
      void shear(double strain);
      void update_geometry();
      void update_geometry(FH fh);
      Vec edge_midpoint(EH eh);
      bool crosses_itself(FH fh);

      //! Check the whole mesh. Returns an empty string if all is well.
      std::string check();

    private:

      std::vector<Vertex<Property>> _vertices;
      std::vector<HalfEdge<Property>> _halfedges;
      std::vector<Edge<Property>> _edges;
      std::vector<Face<Property>> _faces;

      // Erased elements stay in the arrays, marked, so the ids of the others never change.
      int _erased_vertices = 0;
      int _erased_edges = 0;
      int _erased_faces = 0;

      Box _box;
      std::uint32_t _next_uid = 1;
      int _euler = 0;

      HE halfedge(int id) { return HE(&_halfedges, id); }
      HE add_halfedge();
      EH add_edge(HE he, HE hep);
      FH add_face(FaceKind kind);

      void erase(VH vh) { vh->erased = true; _erased_vertices++; }
      void erase(FH fh) { fh->erased = true; _erased_faces++; }
      void erase(EH eh);

      static void link(HE a, HE b) { a->next() = b; b->prev() = a; }
      int count_sides(FH fh);
      void measure(EH eh);
      void measure(FH fh);
  };

  // ---------------------------------------------------------------- building

  template<typename Property>
  HEHandle<Property> Mesh<Property>::add_halfedge()
  {
    _halfedges.emplace_back();
    _halfedges.back().id = static_cast<int>(_halfedges.size()) - 1;
    return halfedge(_halfedges.back().id);
  }

  template<typename Property>
  EdgeHandle<Property> Mesh<Property>::add_edge(HE he, HE hep)
  {
    _edges.emplace_back();
    _edges.back().id = static_cast<int>(_edges.size()) - 1;
    _edges.back().uid = _next_uid++;
    EH eh = edge(_edges.back().id);
    eh->he() = he;
    he->edge() = eh;
    hep->edge() = eh;
    he->pair() = hep;
    hep->pair() = he;
    return eh;
  }

  template<typename Property>
  FaceHandle<Property> Mesh<Property>::add_face(FaceKind kind)
  {
    _faces.emplace_back();
    _faces.back().id = static_cast<int>(_faces.size()) - 1;
    _faces.back().uid = _next_uid++;
    _faces.back().kind = kind;
    return face(_faces.back().id);
  }

  template<typename Property>
  void Mesh<Property>::erase(EH eh)
  {
    HE he = eh->he(), hep = he->pair();
    he->erased = hep->erased = eh->erased = true;
    _erased_edges++;
  }

  template<typename Property>
  void Mesh<Property>::build(const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons, const Box& box)
  {
    _vertices.clear();  _halfedges.clear();  _edges.clear();  _faces.clear();
    _erased_vertices = _erased_edges = _erased_faces = 0;
    _box = box;

    for (const Vec& r : points)
    {
      _vertices.emplace_back();
      _vertices.back().id = static_cast<int>(_vertices.size()) - 1;
      _vertices.back().r = _box.wrap(r);
    }

    // AJM searched the whole list of edges for every new half-edge; an ordered map does the same job quickly.
    std::map<std::pair<int, int>, int> directed;
    for (const auto& polygon : polygons)
    {
      const int n = static_cast<int>(polygon.size());
      if (n < 3)
        throw std::invalid_argument("A cell needs at least three vertices.");
      FH fh = add_face(FaceKind::Cell);
      fh->nsides = n;
      HE first, last;
      for (int k = 0; k < n; k++)
      {
        const int i = polygon[k], j = polygon[(k + 1) % n];
        if (i < 0 || j < 0 || i >= static_cast<int>(_vertices.size()) || j >= static_cast<int>(_vertices.size()) || i == j)
          throw std::invalid_argument("A cell refers to a vertex that does not exist.");
        HE he = add_halfedge();
        if (!directed.emplace(std::make_pair(i, j), he.idx()).second)
          throw std::invalid_argument("Two cells use the same side of a junction.");
        he->from() = vertex(i);
        he->to() = vertex(j);
        he->face() = fh;
        vertex(i)->he() = he;
        if (k == 0)
          first = he;
        else
          link(last, he);
        last = he;
      }
      link(last, first);
      fh->he() = first;
    }

    // Pair the half-edges up. Those left over form the outline.
    std::map<int, int> outline;   // start vertex -> half-edge on the outside
    const int inner = static_cast<int>(_halfedges.size());
    for (int h = 0; h < inner; h++)
    {
      HE he = halfedge(h);
      const int i = he->from().idx(), j = he->to().idx();
      auto it = directed.find(std::make_pair(j, i));
      if (it != directed.end())
      {
        if (i < j)
          add_edge(he, halfedge(it->second));
        continue;
      }
      if (_box.periodic())
        throw std::invalid_argument("A periodic tissue cannot have an open side.");
      HE out = add_halfedge();
      out->from() = vertex(j);
      out->to() = vertex(i);
      add_edge(he, out);
      if (!outline.emplace(j, out.idx()).second)
        throw std::invalid_argument("The outline touches itself.");
    }
    if (!outline.empty())
    {
      FH outside = add_face(FaceKind::Outside);
      for (const auto& entry : outline)
      {
        HE he = halfedge(entry.second);
        he->face() = outside;
        link(he, halfedge(outline.at(he->to().idx())));
      }
      outside->he() = halfedge(outline.begin()->second);
      outside->nsides = count_sides(outside);
      if (outside->nsides != static_cast<int>(outline.size()))
        throw std::invalid_argument("The tissue has a hole or is in several pieces.");
    }

    for (const auto& v : _vertices)
      if (!Vertex<Property>(v).he().valid())
        throw std::invalid_argument("A vertex belongs to no cell.");

    _euler = num_vertices() - num_edges() + num_faces();
    if (_euler != (_box.periodic() ? 0 : 2))
      throw std::invalid_argument("The cells do not form a single connected sheet.");
    update_geometry();
  }

  // ----------------------------------------------------------------- queries

  template<typename Property>
  int Mesh<Property>::coordination(VH vh)
  {
    int n = 0;
    for (HE he : around(vh))
    {
      (void)he;
      n++;
    }
    return n;
  }

  template<typename Property>
  int Mesh<Property>::count_sides(FH fh)
  {
    int n = 0;
    for (HE he : around(fh))
    {
      (void)he;
      n++;
    }
    return n;
  }

  //! Number of vertices of a face where it meets at least two other faces.
  /*! Equal to nsides, unless the face has twofold vertices. A face inside the
   *  tissue always keeps at least three corners. Without that rule a wound
   *  could end up between just two cells, where it can neither flip nor close.
   */
  template<typename Property>
  int Mesh<Property>::corners(FH fh)
  {
    int n = 0;
    for (HE he : around(fh))
      if (coordination(he->from()) > 2)
        n++;
    return n;
  }

  template<typename Property>
  bool Mesh<Property>::on_outline(VH vh)
  {
    for (HE he : around(vh))
      if (he->face()->is_outside())
        return true;
    return false;
  }

  template<typename Property>
  bool Mesh<Property>::on_outline(FH fh)
  {
    for (HE he : around(fh))
      if (on_outline(he->from()))
        return true;
    return false;
  }

  template<typename Property>
  bool Mesh<Property>::share_edge(FH a, FH b)
  {
    for (HE he : around(a->nsides < b->nsides ? a : b))
      if (he->pair()->face() == (a->nsides < b->nsides ? b : a))
        return true;
    return false;
  }

  template<typename Property>
  Vec Mesh<Property>::edge_midpoint(EH eh)
  {
    HE he = eh->he();
    return _box.wrap(he->from()->r + 0.5*_box.min_image(he->to()->r - he->from()->r));
  }

  // ---------------------------------------------------------------------- T1

  template<typename Property>
  T1Result Mesh<Property>::can_T1(EH eh)
  {
    HE he = eh->he(), hep = he->pair();
    VH v1 = he->from(), v2 = he->to();
    if (v1->fixed || v2->fixed)
      return T1Result::Fixed;
    // AJM looked at a stored flag that is set only if both ends are on the
    // outline, and flipped edges with one end there.
    if (on_outline(v1) || on_outline(v2))
      return T1Result::Outline;
    if (coordination(v1) != 3 || coordination(v2) != 3)
      return T1Result::NotThreefold;
    if (corners(he->face()) <= 3 || corners(hep->face()) <= 3)
      return T1Result::Triangle;
    FH a = he->prev()->pair()->face(), b = he->next()->pair()->face();
    if (a == b || (a->is_wound() && b->is_wound()) || share_edge(a, b))
      return T1Result::Neighbours;
    return T1Result::Done;
  }

  //! Flip an edge: the two cells it separates lose contact and the two at its ends gain it.
  /*! This is AJM's direct T1. The edge turns by 90 degrees about its midpoint
   *  and gets the given length. No fourfold vertex is ever created.
   */
  template<typename Property>
  T1Result Mesh<Property>::T1(EH eh, double new_length)
  {
    const T1Result allowed = can_T1(eh);
    if (allowed != T1Result::Done)
      return allowed;

    HE he = eh->he(), hep = he->pair();
    VH v1 = he->from(), v2 = he->to();
    FH f1 = he->face(), f2 = hep->face();

    const Vec l = _box.min_image(v2->r - v1->r);
    const Vec rc = v1->r + 0.5*l;
    Vec across = l.ez_cross_v().unit();     // points into f1
    if (across.len2() == 0.0)               // both ends at the same point: use the line between the two cells
      across = _box.min_image(f1->data().rc - f2->data().rc).unit();
    v1->r = _box.wrap(rc - 0.5*new_length*across);
    v2->r = _box.wrap(rc + 0.5*new_length*across);

    HE he1 = he->prev(), he2 = he->next(), he3 = hep->prev(), he4 = hep->next();
    HE he1p = he1->pair(), he2p = he2->pair(), he3p = he3->pair(), he4p = he4->pair();

    v1->he() = he;
    v2->he() = hep;

    link(he1, he2);
    link(he3, he4);
    link(he4p, he);
    link(he, he1p);
    link(he2p, hep);
    link(hep, he3p);

    he1->to() = v2;
    he1p->from() = v2;
    he3->to() = v1;
    he3p->from() = v1;

    f1->he() = he2;
    f2->he() = he4;
    he->face() = he1p->face();
    hep->face() = he2p->face();
    f1->nsides--;
    f2->nsides--;
    he->face()->nsides++;
    hep->face()->nsides++;
    he->data().renew();
    hep->data().renew();

    update_geometry(f1);
    update_geometry(f2);
    update_geometry(he->face());
    update_geometry(hep->face());
    return T1Result::Done;
  }

  // ------------------------------------------------- removing small features

  template<typename Property>
  bool Mesh<Property>::can_dissolve(VH vh)
  {
    if (vh->fixed || coordination(vh) != 2)
      return false;
    HE h1 = vh->he(), h2 = h1->pair()->next();
    return h1->face()->nsides > 3 && h2->face()->nsides > 3 && h1->to() != h2->to();
  }

  //! Remove a vertex that has only two edges and join them into one.
  template<typename Property>
  bool Mesh<Property>::dissolve(VH vh)
  {
    if (!can_dissolve(vh))
      return false;
    HE h1 = vh->he(), h2 = h1->pair()->next();     // the edge of h1 goes, the edge of h2 stays
    HE h1p = h1->pair(), h2p = h2->pair();
    VH a = h1->to();
    FH f1 = h1->face(), f2 = h2->face();
    HE after = h1->next(), before = h1p->prev();

    h2p->data().join(h1->data());
    h2->data().join(h1p->data());
    link(h2p, after);
    link(before, h2);
    h2p->to() = a;
    h2->from() = a;
    a->he() = h2;
    f1->he() = h2p;
    f2->he() = h2;
    f1->nsides--;
    f2->nsides--;
    erase(h1->edge());
    erase(vh);

    update_geometry(f1);
    update_geometry(f2);
    return true;
  }

  template<typename Property>
  bool Mesh<Property>::can_remove_triangle(FH fh)
  {
    if (fh->nsides != 3)
      return false;
    for (HE he : around(fh))
    {
      FH other = he->pair()->face();
      if (other->is_outside() || corners(other) <= 3)
        return false;
      if (other == he->next()->pair()->face())
        return false;
      if (he->from()->fixed || on_outline(he->from()) || coordination(he->from()) != 3)
        return false;
    }
    return true;
  }

  //! Shrink a triangular face to a point (a T2). Its three neighbours then meet at one threefold vertex.
  /*! AJM's remove_face accepts any number of sides and can leave a rosette
   *  that later has to be split. Here larger faces first lose sides by T1s.
   */
  template<typename Property>
  bool Mesh<Property>::remove_triangle(FH fh)
  {
    if (!can_remove_triangle(fh))
      return false;
    HE he[3], out[3];
    he[0] = fh->he();
    he[1] = he[0]->next();
    he[2] = he[1]->next();
    for (int i = 0; i < 3; i++)
      out[i] = he[i]->pair()->next();     // leaves the triangle's vertex i, with neighbour i on its left

    VH keep = he[0]->from();
    FH neighbour[3];
    for (int i = 0; i < 3; i++)
      neighbour[i] = he[i]->pair()->face();
    // The incentre: the middle of a compact triangle, but the middle of the short side of a narrow slit.
    {
      const Vec p1 = he[0]->data().l, p2 = -he[2]->data().l;      // vertices 1 and 2 relative to vertex 0
      const double w0 = he[1]->data().len, w1 = he[2]->data().len, w2 = he[0]->data().len;
      if (w0 + w1 + w2 > 0.0)
        keep->r = _box.wrap(keep->r + (1.0/(w0 + w1 + w2))*(w1*p1 + w2*p2));
    }

    for (int i = 0; i < 3; i++)
    {
      out[i]->from() = keep;
      out[i]->pair()->to() = keep;
      link(out[i]->pair(), out[(i + 2) % 3]);
      neighbour[i]->he() = out[i];
      neighbour[i]->nsides--;
    }
    keep->he() = out[0];
    erase(he[1]->from());
    erase(he[2]->from());
    for (int i = 0; i < 3; i++)
      erase(he[i]->edge());
    erase(fh);

    for (int i = 0; i < 3; i++)
      update_geometry(neighbour[i]);
    return true;
  }

  // ----------------------------------------------------------------- merging

  //! Join several faces into one by removing every edge between them.
  /*! Used both for ablation (the result is a wound) and for fusing cells (the
   *  result is a cell). It replaces AJM's remove_edge, which failed if the
   *  same face lay on both sides of the edge. If the kind is Outside, the
   *  region must contain the outside, and the rest of it is cut away.
   *
   *  Nothing changes unless the merged face would be a simple patch, i.e. it
   *  is in one piece, does not enclose other cells and does not wrap around a
   *  periodic box. Otherwise the result is invalid and reason says why.
   */
  template<typename Property>
  FaceHandle<Property> Mesh<Property>::merge(const std::vector<FH>& region, FaceKind kind, std::string& reason)
  {
    reason.clear();
    std::set<int> inside;
    for (FH fh : region)
    {
      if (!fh.valid() || fh->erased || (fh->is_outside() && kind != FaceKind::Outside))
      {
        reason = "The selection contains something that is not part of the tissue.";
        return FH();
      }
      inside.insert(fh.idx());
    }
    if (inside.empty())
    {
      reason = "Nothing is selected.";
      return FH();
    }

    std::vector<HE> margin;
    std::set<int> interior_edges, region_vertices, margin_vertices;
    for (int f : inside)
      for (HE he : around(face(f)))
      {
        region_vertices.insert(he->from().idx());
        if (inside.count(he->pair()->face().idx()))
          interior_edges.insert(he->edge().idx());
        else
          margin.push_back(he);
      }
    if (margin.empty())
    {
      reason = "This would remove the whole tissue.";
      return FH();
    }

    // Walk along the margin. In a simple patch one walk covers all of it and passes each vertex once.
    std::vector<HE> loop;
    HE he = margin.front();
    do
    {
      loop.push_back(he);
      margin_vertices.insert(he->from().idx());
      he = he->next();
      while (inside.count(he->pair()->face().idx()))
        he = he->pair()->next();
    } while (he != margin.front() && loop.size() <= margin.size());

    const int euler = static_cast<int>(region_vertices.size()) - static_cast<int>(interior_edges.size() + margin.size())
                      + static_cast<int>(inside.size());
    if (loop.size() != margin.size() || margin_vertices.size() != loop.size() || euler != 1)
    {
      reason = kind == FaceKind::Outside ? "This would cut the tissue into separate pieces."
                                         : "The selection must be one patch that does not cut other cells loose.";
      return FH();
    }
    int corners_left = 0;
    bool outline = false;
    std::map<int, int> corners_lost;                  // by the cells around the region
    for (HE h : loop)
    {
      int kept = 0;
      for (HE spoke : around(h->from()))
        if (!interior_edges.count(spoke->edge().idx()))
          kept++;
      if (kept > 2)
        corners_left++;
      else if (coordination(h->from()) > 2)
        corners_lost[h->pair()->face().idx()]++;
      outline = outline || on_outline(h->from());
    }
    if (kind == FaceKind::Outside)
      corners_lost.clear();                           // the cells that remain there are at the outline now, where the rule does not hold
    else if (loop.size() < 3 || (corners_left < 3 && !outline))
    {
      reason = "The merged region would touch fewer than three cells.";
      return FH();
    }
    for (const auto& lost : corners_lost)
      if (!on_outline(face(lost.first)) && corners(face(lost.first)) - lost.second < 3)
      {
        reason = "A cell next to the selection would touch fewer than three others.";
        return FH();
      }

    FH keep = region.front();
    for (std::size_t k = 0; k < loop.size(); k++)
    {
      link(loop[k], loop[(k + 1) % loop.size()]);
      loop[k]->face() = keep;
      loop[k]->from()->he() = loop[k];
    }
    for (int e : interior_edges)
      erase(edge(e));
    for (int v : region_vertices)
      if (!margin_vertices.count(v))
        erase(vertex(v));
    for (int f : inside)
      if (f != keep.idx())
        erase(face(f));
    keep->he() = loop.front();
    keep->nsides = static_cast<int>(loop.size());
    if (keep->kind != kind)
      keep->uid = _next_uid++;
    keep->kind = kind;

    update_geometry(keep);
    return keep;
  }

  // --------------------------------------------------------------- splitting

  //! Put a new vertex on an edge, at a fraction s of the way along a half-edge.
  /*! The half-edge then ends at the new vertex. Its successor goes on to the old end.
   *  On an outline that is held in place, the new vertex is held as well.
   */
  template<typename Property>
  VertexHandle<Property> Mesh<Property>::insert_vertex(HE he, double s)
  {
    HE hep = he->pair();
    VH a = he->from(), b = he->to();
    const Vec r = _box.wrap(a->r + s*_box.min_image(b->r - a->r));
    _vertices.emplace_back();
    _vertices.back().id = static_cast<int>(_vertices.size()) - 1;
    _vertices.back().r = r;
    _vertices.back().fixed = a->fixed && b->fixed && (he->face()->is_outside() || hep->face()->is_outside());
    VH m = vertex(_vertices.back().id);

    HE on = add_halfedge(), back = add_halfedge();      // m to b and b to m
    on->data() = he->data();
    back->data() = hep->data();
    on->from() = back->to() = m;
    on->to() = back->from() = b;
    on->face() = he->face();
    back->face() = hep->face();
    link(on, he->next());
    link(he, on);
    link(hep->prev(), back);
    link(back, hep);
    he->to() = hep->from() = m;
    m->he() = on;
    b->he() = back;
    add_edge(on, back);
    he->face()->nsides++;
    hep->face()->nsides++;
    measure(he->edge());
    measure(on->edge());
    return m;
  }

  //! Split a face by a new edge between the starting points of two of its half-edges.
  /*! The new face takes the half-edges from a up to the one before b. It is of
   *  the same kind, and its he() is the new edge. Invalid if the two points
   *  are joined already.
   */
  template<typename Property>
  FaceHandle<Property> Mesh<Property>::connect(HE a, HE b)
  {
    FH old = a->face();
    if (b->face() != old || a == b || a->next() == b || b->next() == a)
      return FH();
    HE before_a = a->prev(), before_b = b->prev();
    HE close = add_halfedge(), rest = add_halfedge();
    close->from() = rest->to() = b->from();
    close->to() = rest->from() = a->from();
    link(before_b, close);
    link(close, a);
    link(before_a, rest);
    link(rest, b);
    add_edge(close, rest);

    FH fresh = add_face(old->kind);
    fresh->he() = close;
    old->he() = rest;
    rest->face() = old;
    HE he = close;
    do
    {
      he->face() = fresh;
      he = he->next();
    } while (he != close);
    fresh->nsides = count_sides(fresh);
    old->nsides = count_sides(old);
    update_geometry(fresh);
    update_geometry(old);
    return fresh;
  }

  // --------------------------------------------------------------- starting over

  //! Give the cells of a periodic tissue other contacts: polygons[k] is that of cells[k], as in build().
  /*! Cells that are not listed disappear. The others keep their ids and data,
   *  and so do the junctions between cells that are neighbours before and
   *  after. If the polygons do not fit together this throws, and nothing has
   *  changed. Returns the number of junctions between cells that were not
   *  neighbours before.
   */
  template<typename Property>
  int Mesh<Property>::rewire(const std::vector<FH>& cells, const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons)
  {
    struct Side
    {
      int cell, from, to, pair = -1, edge = -1;
    };
    std::vector<Side> sides;
    std::map<std::pair<int, int>, int> directed;
    if (!_box.periodic() || cells.size() != polygons.size())
      throw std::invalid_argument("These are not the polygons of this tissue.");
    for (std::size_t k = 0; k < cells.size(); k++)
    {
      const int n = static_cast<int>(polygons[k].size());
      if (n < 3)
        throw std::invalid_argument("A cell needs at least three vertices.");
      for (int j = 0; j < n; j++)
      {
        const int a = polygons[k][j], b = polygons[k][(j + 1) % n];
        if (a < 0 || b < 0 || a >= static_cast<int>(points.size()) || b >= static_cast<int>(points.size()) || a == b)
          throw std::invalid_argument("A cell refers to a vertex that does not exist.");
        if (!directed.emplace(std::make_pair(a, b), static_cast<int>(sides.size())).second)
          throw std::invalid_argument("Two cells use the same side of a junction.");
        Side side;
        side.cell = cells[k].idx();
        side.from = a;
        side.to = b;
        sides.push_back(side);
      }
    }
    for (Side& side : sides)
    {
      auto other = directed.find(std::make_pair(side.to, side.from));
      if (other == directed.end())
        throw std::invalid_argument("A periodic tissue cannot have an open side.");
      side.pair = other->second;
    }
    if (2*points.size() + 2*cells.size() != sides.size())
      throw std::invalid_argument("The cells do not form a single connected sheet.");

    // Junctions that stay keep their places in the arrays.
    std::map<std::pair<int, int>, int> known;
    std::set<int> spare;
    for (EH eh : edges())
    {
      const int a = eh->he()->face().idx(), b = eh->he()->pair()->face().idx();
      if (!known.emplace(std::minmax(a, b), eh.idx()).second)
        spare.insert(eh.idx());                        // in a small box two cells can meet twice
    }
    for (std::size_t k = 0; k < sides.size(); k++)
    {
      if (sides[k].edge >= 0)
        continue;
      Side &one = sides[k], &two = sides[one.pair];
      auto old = known.find(std::minmax(one.cell, two.cell));
      if (old == known.end())
        continue;
      one.edge = two.edge = old->second;
      known.erase(old);
    }
    for (const auto& left : known)
      spare.insert(left.second);

    std::vector<int> corners;
    for (VH vh : vertices())
      corners.push_back(vh.idx());
    while (corners.size() < points.size())
    {
      _vertices.emplace_back();
      _vertices.back().id = static_cast<int>(_vertices.size()) - 1;
      corners.push_back(_vertices.back().id);
    }
    for (; corners.size() > points.size(); corners.pop_back())
      erase(vertex(corners.back()));
    for (std::size_t k = 0; k < points.size(); k++)
    {
      vertex(corners[k])->r = _box.wrap(points[k]);
      vertex(corners[k])->fixed = false;
    }
    std::set<int> staying;
    for (FH fh : cells)
      staying.insert(fh.idx());
    for (FH fh : faces())
      if (!staying.count(fh.idx()))
        erase(fh);

    int fresh = 0;
    std::vector<int> half(sides.size(), -1);           // the half-edge of every side
    for (std::size_t k = 0; k < sides.size(); k++)
    {
      Side& side = sides[k];
      if (half[k] >= 0)
        continue;
      if (side.edge >= 0)
      {
        HE he = edge(side.edge)->he();
        if (he->face().idx() != side.cell)
          he = he->pair();
        half[k] = he.idx();
        half[side.pair] = he->pair().idx();
        continue;
      }
      fresh++;
      EH eh;
      if (spare.empty())
      {
        HE one = add_halfedge(), two = add_halfedge();
        eh = add_edge(one, two);
      }
      else
      {
        eh = edge(*spare.begin());
        spare.erase(spare.begin());
        eh->uid = _next_uid++;
        eh->data() = typename Property::EdgeProperty();
        eh->he()->data() = eh->he()->pair()->data() = typename Property::HEProperty();
      }
      half[k] = eh->he().idx();
      half[side.pair] = eh->he()->pair().idx();
    }
    for (int left : spare)
      erase(edge(left));

    std::size_t k = 0;
    for (std::size_t c = 0; c < cells.size(); c++)
    {
      FH fh = cells[c];
      const std::size_t first = k, n = polygons[c].size();
      for (; k < first + n; k++)
      {
        HE he = halfedge(half[k]);
        he->from() = vertex(corners[sides[k].from]);
        he->to() = vertex(corners[sides[k].to]);
        he->face() = fh;
        he->from()->he() = he;
        link(he, halfedge(half[first + (k - first + 1) % n]));
      }
      fh->he() = halfedge(half[first]);
      fh->nsides = static_cast<int>(n);
    }
    update_geometry();
    return fresh;
  }

  // ---------------------------------------------------------------- geometry

  template<typename Property>
  void Mesh<Property>::measure(EH eh)
  {
    HE he = eh->he(), hep = he->pair();
    const Vec l = _box.min_image(he->to()->r - he->from()->r);
    he->data().l = l;
    hep->data().l = -l;
    he->data().len = hep->data().len = l.len();
  }

  //! Area, perimeter and centroid, once the edges have been measured.
  /*! Adding up edge vectors keeps a face in one piece however large it is.
   *  AJM took the nearest image relative to the first vertex, which fails for
   *  faces wider than half the box, such as a large wound.
   */
  template<typename Property>
  void Mesh<Property>::measure(FH fh)
  {
    double area2 = 0.0, perim = 0.0;
    Vec p, moment, mean;
    for (HE he : around(fh))
    {
      const Vec q = p + he->data().l;
      const double c = cross(p, q);
      area2 += c;
      moment += c*(p + q);
      mean += p;
      perim += he->data().len;
      p = q;
    }
    auto& d = fh->data();
    d.perim = perim;
    if (fh->is_outside())
    {
      d.area = 0.0;
      d.rc = Vec();
      return;
    }
    d.area = 0.5*area2;
    const Vec offset = (std::fabs(area2) > 1e-12*perim*perim) ? (1.0/(3.0*area2))*moment : (1.0/fh->nsides)*mean;
    d.rc = _box.wrap(fh->he()->from()->r + offset);
  }

  //! Deform the tissue and its periodic box together, x -> x + gamma y, until the strain of the box has the given value.
  /*! Call update_geometry() afterwards. This is AJM's transform(1, d gamma, 0, 1), but the box stays a rectangle. */
  template<typename Property>
  void Mesh<Property>::shear(double strain)
  {
    const double change = strain - _box.strain();
    _box.set_strain(strain);
    for (VH vh : vertices())
      vh->r = _box.wrap(Vec(vh->r.x + change*vh->r.y, vh->r.y));
  }

  //! Measure everything. Needed after the vertices have moved.
  template<typename Property>
  void Mesh<Property>::update_geometry()
  {
    for (EH eh : edges())
      measure(eh);
    for (FH fh : faces())
      measure(fh);
  }

  //! Measure one face and its edges. Enough after a local change of connectivity.
  template<typename Property>
  void Mesh<Property>::update_geometry(FH fh)
  {
    for (HE he : around(fh))
      measure(he->edge());
    measure(fh);
  }

  //! True if the boundary of a face runs through itself.
  template<typename Property>
  bool Mesh<Property>::crosses_itself(FH fh)
  {
    std::vector<Vec> p(1);
    for (HE he : around(fh))
      p.push_back(p.back() + he->data().l);
    const std::size_t n = p.size() - 1;
    for (std::size_t i = 0; i + 2 < n; i++)
      for (std::size_t j = i + 2; j < n; j++)
      {
        if ((i == 0 && j == n - 1) ||
            std::max(p[i].x, p[i + 1].x) < std::min(p[j].x, p[j + 1].x) || std::max(p[j].x, p[j + 1].x) < std::min(p[i].x, p[i + 1].x))
          continue;
        if (segments_cross(p[i], p[i + 1], p[j], p[j + 1]))
          return true;
      }
    return false;
  }

  // --------------------------------------------------------------- integrity

  template<typename Property>
  std::string Mesh<Property>::check()
  {
    auto bad = [](const char* what, int id) { return std::string(what) + " " + std::to_string(id); };
    int live_halfedges = 0;
    for (auto& h : _halfedges)
    {
      if (h.erased)
        continue;
      live_halfedges++;
      HE he = halfedge(h.id);
      if (!h.next().valid() || !h.prev().valid() || !h.pair().valid() || !h.from().valid() || !h.to().valid() ||
          !h.face().valid() || !h.edge().valid())
        return bad("Missing link at half-edge", h.id);
      if (h.next()->erased || h.prev()->erased || h.pair()->erased || h.from()->erased || h.to()->erased ||
          h.face()->erased || h.edge()->erased)
        return bad("Link to an erased element at half-edge", h.id);
      if (h.next()->prev() != he || h.prev()->next() != he || h.pair()->pair() != he || h.pair() == he)
        return bad("Broken loop or pair at half-edge", h.id);
      if (h.next()->from() != h.to() || h.pair()->from() != h.to() || h.pair()->to() != h.from() || h.from() == h.to())
        return bad("Wrong end point at half-edge", h.id);
      if (h.next()->face() != h.face() || h.pair()->edge() != h.edge() || h.pair()->face() == h.face())
        return bad("Wrong face or edge at half-edge", h.id);
    }
    if (live_halfedges != 2*num_edges())
      return "The number of half-edges is not twice the number of edges";
    for (EH eh : edges())
    {
      if (eh->he()->erased || eh->he()->edge() != eh)
        return bad("Wrong half-edge at edge", eh.idx());
      if (!eh->he()->face()->is_cell() && !eh->he()->pair()->face()->is_cell())
        return bad("No cell on either side of edge", eh.idx());
    }
    int corners = 0;
    for (VH vh : vertices())
    {
      if (vh->he()->erased || vh->he()->from() != vh)
        return bad("Wrong half-edge at vertex", vh.idx());
      const int z = coordination(vh);
      if (z < 2)
        return bad("Loose end at vertex", vh.idx());
      corners += z;
    }
    if (corners != live_halfedges)
      return "Two fans share a vertex";
    int sides = 0;
    for (FH fh : faces())
    {
      if (fh->he()->erased || fh->he()->face() != fh)
        return bad("Wrong half-edge at face", fh.idx());
      const int n = count_sides(fh);
      if (n != fh->nsides || n < 3)
        return bad("Wrong number of sides at face", fh.idx());
      sides += n;
    }
    if (sides != live_halfedges)
      return "A face has more than one loop";
    if (num_vertices() - num_edges() + num_faces() != _euler)
      return "V - E + F has changed";
    return "";
  }

}
