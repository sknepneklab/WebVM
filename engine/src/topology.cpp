#include "topology.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace webvm
{

  bool Topology::step()
  {
    bool changed = false;
    if (t1_enabled)
      changed = flip_short_edges();
    for (FH fh : _tissue.faces())
    {
      if (fh->is_wound())
        changed = close_wound(fh) || changed;
      else if (extrude_cells && fh->is_cell() && fh->nsides == 3 && fh->data().area < min_length*min_length)
        if (_tissue.remove_triangle(fh))
        {
          _events.cells_extruded++;
          changed = true;
        }
    }
    if (changed)
      _version++;
    return changed;
  }

  T1Result Topology::flip(EH eh)
  {
    const std::uint32_t a = eh->he()->face()->uid, b = eh->he()->pair()->face()->uid;
    const T1Result result = _tissue.T1(eh, new_length);
    if (result != T1Result::Done)
      return result;
    _events.t1++;
    auto& d = eh->data();
    const std::uint32_t c = eh->he()->face()->uid, e = eh->he()->pair()->face()->uid;
    if ((c == d.lost_a && e == d.lost_b) || (c == d.lost_b && e == d.lost_a))
    {
      _events.t1_undone++;
      d.lost_a = d.lost_b = 0;
    }
    else
    {
      d.lost_a = a;
      d.lost_b = b;
    }
    return T1Result::Done;
  }

  bool Topology::flip_short_edges()
  {
    bool changed = false;
    for (EH eh : _tissue.edges())
    {
      if (eh->he()->data().len >= min_length)
        continue;
      const T1Result result = flip(eh);
      if (result == T1Result::Done)
        changed = true;
      else if (result == T1Result::NotThreefold)
      {
        // A twofold vertex left behind by a cut. Joining its two edges changes no contacts.
        VH a = eh->he()->from(), b = eh->he()->to();
        if (_tissue.dissolve(a) || _tissue.dissolve(b))
          changed = true;
      }
    }
    return changed;
  }

  bool Topology::is_narrow(FH wound) const
  {
    // For a long slit this is its width, for a compact wound the radius of the inscribed circle.
    // Constraints keep the two sides of a slit min_length apart, so the limit must lie above that.
    return 2.0*wound->data().area/wound->data().perim < 1.5*min_length;
  }

  //! Close a wound that has become small.
  /*! While a wound shrinks, its short sides flip like any other junction and
   *  it loses its neighbours one by one. Once it is about as narrow as the
   *  shortest junction allowed, the rest is done here, one step at a time:
   *  remove twofold vertices, zip it up from its sharpest corner, remove the
   *  last triangle.
   */
  bool Topology::close_wound(FH wound)
  {
    const bool narrow = is_narrow(wound);

    if (narrow)
      for (HE he : _tissue.around(wound))
        if (_tissue.dissolve(he->from()))
          return true;

    if (wound->nsides == 3)
    {
      double shortest = std::numeric_limits<double>::max();
      for (HE he : _tissue.around(wound))
        shortest = std::min(shortest, he->data().len);
      if ((narrow || shortest < min_length) && _tissue.remove_triangle(wound))
      {
        _events.wounds_closed++;
        return true;
      }
      return false;
    }

    if (narrow && t1_enabled)
    {
      // At the sharpest corner two cells already meet. Pull that corner along the shorter of its two sides,
      // so that the junction between them covers it, and flip what is left of the side.
      std::vector<std::pair<double, HE>> corners;          // the side that starts at the corner, sharpest first
      for (HE he : _tissue.around(wound))
        corners.emplace_back(dot(he->data().direction(), he->prev()->data().direction()), he);
      std::sort(corners.begin(), corners.end(),
                [](const auto& a, const auto& b) { return a.first < b.first; });
      for (const auto& corner : corners)
      {
        HE after = corner.second, previous = after->prev();
        VH tip = after->from();
        if (after->data().len > previous->data().len)
          std::swap(after, previous);
        for (HE side : {after, previous})
        {
          if (_tissue.can_T1(side->edge()) != T1Result::Done)
            continue;
          const Vec l = side->from() == tip ? side->data().l : -side->data().l;
          const double excess = side->data().len - min_length;
          if (excess > 0.0)
            tip->r = _tissue.box().wrap(tip->r + (excess/side->data().len)*l);
          flip(side->edge());
          return true;
        }
      }
    }
    return false;
  }

  bool Topology::make_wound(const std::vector<FH>& cells, std::string& reason)
  {
    std::vector<FH> wounds, region;
    std::set<int> seen;
    for (FH fh : cells)
    {
      if (_tissue.on_outline(fh))
      {
        reason = "Cells at the edge of the tissue cannot be ablated.";
        return false;
      }
      if (fh->is_wound() && seen.insert(fh.idx()).second)
        wounds.push_back(fh);
      for (HE he : _tissue.around(fh))
      {
        FH other = he->pair()->face();
        if (other->is_wound() && seen.insert(other.idx()).second)
          wounds.push_back(other);
      }
    }
    region = wounds;                                 // first, so an existing wound keeps its identity
    int cut = 0;
    for (FH fh : cells)
      if (fh->is_cell() && seen.insert(fh.idx()).second)
      {
        region.push_back(fh);
        cut++;
      }
    FH wound = _tissue.merge(region, FaceKind::Wound, reason);
    if (!wound.valid())
      return false;
    _events.cells_ablated += cut;
    if (wounds.empty())
      _events.wounds_made++;
    _version++;
    return true;
  }

  bool Topology::ablate_junction(int id, std::string& reason)
  {
    EH eh = _tissue.edge(id);
    if (!eh.valid() || eh->erased)
    {
      reason = "This junction no longer exists.";
      return false;
    }
    FH a = eh->he()->face(), b = eh->he()->pair()->face();
    if (a->is_outside() || b->is_outside())
    {
      reason = "Junctions at the edge of the tissue cannot be ablated.";
      return false;
    }
    return make_wound({a, b}, reason);
  }

  bool Topology::ablate_cells(const std::vector<int>& ids, std::string& reason)
  {
    std::vector<FH> cells;
    for (int id : ids)
    {
      FH fh = _tissue.face(id);
      if (!fh.valid() || fh->erased || !fh->is_cell())
      {
        reason = "This cell no longer exists.";
        return false;
      }
      cells.push_back(fh);
    }
    if (cells.empty())
    {
      reason = "Nothing is selected.";
      return false;
    }
    return make_wound(cells, reason);
  }

  bool Topology::fuse_cells(int id, std::string& reason)
  {
    EH eh = _tissue.edge(id);
    if (!eh.valid() || eh->erased)
    {
      reason = "This junction no longer exists.";
      return false;
    }
    FH a = eh->he()->face(), b = eh->he()->pair()->face();
    if (!a->is_cell() || !b->is_cell())
    {
      reason = "Only two cells can fuse.";
      return false;
    }
    // As in AJM: preferred areas add up, and so do preferred perimeters, less the two sides that vanish.
    double shared = 0.0;
    for (HE he : _tissue.around(a))
      if (he->pair()->face() == b)
        shared += 2.0*he->data().len;
    const double A0 = a->data().A0 + b->data().A0;
    const double P0 = std::max(0.0, a->data().P0 + b->data().P0 - shared);   // shared: this junction only
    const int size = a->data().size + b->data().size;
    shared += a->data().shared + b->data().shared;
    FH cell = _tissue.merge({a, b}, FaceKind::Cell, reason);
    if (!cell.valid())
      return false;
    cell->data().size = size;
    cell->data().shared = shared;
    cell->data().A0 = A0;
    cell->data().P0 = P0;
    _events.cells_fused++;
    _version++;
    return true;
  }

}
