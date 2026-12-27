#include "topology.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace webvm
{

  std::string explain(T1Result result)
  {
    switch (result)
    {
      case T1Result::Done:         return "";
      case T1Result::Fixed:        return "One end of this junction is held in place.";
      case T1Result::Outline:      return "Junctions that touch the edge of the tissue cannot flip.";
      case T1Result::NotThreefold: return "This junction cannot flip, because three junctions must meet at each of its ends.";
      case T1Result::Triangle:     return "This junction cannot flip, because a cell next to it would touch fewer than three others.";
      case T1Result::Neighbours:   return "This junction cannot flip, because the two cells that would meet already touch.";
    }
    return "";
  }

  bool Topology::step()
  {
    bool changed = flip_short_edges();
    for (FH fh : _tissue.faces())
    {
      if (fh->is_cell() && fh->data().leaving && _tissue.on_outline(fh))
      {
        std::string reason;
        if (cut_out({fh}, reason))
        {
          _events.cells_removed++;
          changed = true;
        }
        else
        {
          fh->data().leaving = false;                // it holds the tissue together, so it has to stay
          fh->data().goal = 1.0;
        }
      }
      else if (fh->is_wound() || (fh->is_cell() && fh->data().leaving))
        changed = close(fh) || changed;
      else if (extrude_cells && fh->is_cell() && fh->nsides == 3 && fh->data().area < min_length*min_length)
        if (_tissue.remove_triangle(fh))
        {
          _events.cells_removed++;
          changed = true;
        }
    }
    if (changed)
      _version++;
    return changed;
  }

  void Topology::limit_flips(int most)
  {
    _most_flips = most;
    for (EH eh : _tissue.edges())
      eh->data().flips = 0;
  }

  T1Result Topology::flip(EH eh)
  {
    const std::uint32_t a = eh->he()->face()->uid, b = eh->he()->pair()->face()->uid;
    const T1Result result = _tissue.T1(eh, new_length);
    if (result != T1Result::Done)
      return result;
    _events.t1++;
    auto& d = eh->data();
    d.flips++;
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

  T1Result Topology::flip_junction(int id)
  {
    const T1Result result = flip(_tissue.edge(id));
    if (result == T1Result::Done)
      _version++;
    return result;
  }

  void Topology::rewire(const std::vector<FH>& cells, const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons)
  {
    const int before = _tissue.num_faces();
    const int fresh = _tissue.rewire(cells, points, polygons);
    const int removed = before - _tissue.num_faces();
    if (removed == 0)
      _events.t1 += fresh;                             // new neighbours of a gap that was filled are no T1s
    _events.cells_removed += removed;
    _version++;
  }

  bool Topology::flip_short_edges()
  {
    bool changed = false;
    for (EH eh : _tissue.edges())
    {
      HE he = eh->he(), hep = he->pair();
      const double len = he->data().len;
      if (len >= 2.0*min_length)
        continue;
      auto leaving = [](FH fh) { return fh->is_cell() && fh->data().leaving; };
      if (leaving(he->face()) || leaving(hep->face()))
      {
        // A leaving cell has to lose its sides even if junctions do not flip otherwise. They flip at twice the
        // usual length, before the constraints can keep them from getting shorter.
      }
      else if (!t1_enabled || len >= min_length || leaving(he->prev()->pair()->face()) || leaving(he->next()->pair()->face()))
        continue;                                    // and it does not get new sides
      if (_most_flips > 0 && eh->data().flips >= _most_flips)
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

  //! Close a wound, or the gap left by a leaving cell, that has become small.
  /*! While a wound shrinks, its short sides flip like any other junction and
   *  it loses its neighbours one by one. Once it is about as narrow as the
   *  shortest junction allowed, the rest is done here, one step at a time:
   *  remove twofold vertices, zip it up from its sharpest corner, remove the
   *  last triangle.
   */
  bool Topology::close(FH wound)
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
        (wound->is_wound() ? _events.wounds_closed : _events.cells_removed)++;
        return true;
      }
      return false;
    }

    if (narrow && (t1_enabled || wound->is_cell()))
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

  //! Turn ids into cells, each of them once.
  bool Topology::find_cells(const std::vector<int>& ids, std::vector<FH>& cells, std::string& reason)
  {
    std::set<int> seen;
    for (int id : ids)
    {
      FH fh = _tissue.face(id);
      if (!fh.valid() || fh->erased || !fh->is_cell())
      {
        reason = "This cell no longer exists.";
        return false;
      }
      if (seen.insert(id).second)
        cells.push_back(fh);
    }
    if (cells.empty())
      reason = "Nothing is selected.";
    return !cells.empty();
  }

  //! Sort cells into groups in which one can go from any cell to any other across junctions.
  std::vector<std::vector<FH>> Topology::patches(const std::vector<FH>& cells)
  {
    std::set<int> left;
    for (FH fh : cells)
      left.insert(fh.idx());
    std::vector<std::vector<FH>> result;
    for (FH first : cells)
    {
      if (!left.erase(first.idx()))
        continue;
      std::vector<FH> patch{first};
      for (std::size_t k = 0; k < patch.size(); k++)
        for (HE he : _tissue.around(FH(patch[k])))
          if (left.erase(he->pair()->face().idx()))
            patch.push_back(he->pair()->face());
      result.push_back(patch);
    }
    return result;
  }

  //! Cut a patch of cells out of the tissue.
  /*! What is left is a wound or, if the patch reaches the edge of the tissue,
   *  a new outline. Wounds next to the patch become part of it.
   */
  bool Topology::cut_out(const std::vector<FH>& patch, std::string& reason)
  {
    std::vector<FH> region;                          // wounds first, so an existing wound keeps its identity
    std::set<int> seen;
    bool open = false;
    for (FH fh : patch)
    {
      open = open || _tissue.on_outline(fh);
      for (HE he : _tissue.around(fh))
      {
        FH other = he->pair()->face();
        if (other->is_wound() && seen.insert(other.idx()).second)
          region.push_back(other);
      }
    }
    const bool new_wound = region.empty() && !open;
    if (open)
      for (FH fh : _tissue.faces())
        if (fh->is_outside())
          region.insert(region.begin(), fh);
    region.insert(region.end(), patch.begin(), patch.end());
    if (!_tissue.merge(region, open ? FaceKind::Outside : FaceKind::Wound, reason).valid())
      return false;
    _events.wounds_made += new_wound;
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
    std::vector<int> cells;
    for (FH fh : {eh->he()->face(), eh->he()->pair()->face()})
      if (fh->is_cell())
        cells.push_back(fh.idx());
    return ablate_cells(cells, reason);
  }

  bool Topology::ablate_cells(const std::vector<int>& ids, std::string& reason)
  {
    std::vector<FH> cells;
    if (!find_cells(ids, cells, reason))
      return false;
    bool any = false;
    for (const auto& patch : patches(cells))
      if (cut_out(patch, reason))
      {
        _events.cells_ablated += static_cast<int>(patch.size());
        any = true;
      }
    return any;
  }

  bool Topology::remove_cells(const std::vector<int>& ids, std::string& reason)
  {
    std::vector<FH> cells, outer;
    if (!find_cells(ids, cells, reason))
      return false;
    int staying = 0;
    for (FH fh : _tissue.faces())
      staying += fh->is_cell() && !fh->data().leaving;
    for (FH fh : cells)
      staying -= !fh->data().leaving;
    const int fewest = _tissue.box().periodic() ? 12 : 1;
    if (staying < fewest)
    {
      reason = _tissue.box().periodic() ? "At least 12 cells must stay in a periodic box." : "At least one cell must stay.";
      return false;
    }
    bool any = false;
    for (FH fh : cells)
      if (_tissue.on_outline(fh))
        outer.push_back(fh);
      else
      {
        fh->data().leaving = true;
        fh->data().goal = 0.0;
        any = true;
      }
    for (const auto& patch : patches(outer))
      if (cut_out(patch, reason))
      {
        _events.cells_removed += static_cast<int>(patch.size());
        any = true;
      }
    if (any)
      _version++;
    return any;
  }

  bool Topology::fuse_cells(const std::vector<int>& ids, std::string& reason)
  {
    std::vector<FH> cells;
    if (!find_cells(ids, cells, reason))
      return false;
    if (cells.size() < 2)
    {
      reason = "It takes at least two cells to fuse.";
      return false;
    }
    // As in AJM: preferred areas add up, and so do preferred perimeters, less the two sides that vanish.
    std::set<int> inside;
    for (FH fh : cells)
      inside.insert(fh.idx());
    auto sum = cells.front()->data();
    sum.A0 = sum.P0 = sum.size = sum.girth = sum.shared = sum.goal = 0.0;
    double lost = 0.0;
    Vec push, vel, flow;
    for (FH fh : cells)
    {
      const auto& d = fh->data();
      push += d.n;
      vel += (1.0/cells.size())*d.vel;
      flow += (1.0/cells.size())*d.flow;
      sum.A0 += d.A0;
      sum.P0 += d.P0;
      sum.size += d.size;
      sum.girth += d.girth;
      sum.shared += d.shared;
      sum.goal += d.leaving ? d.size : d.goal;
      for (HE he : _tissue.around(fh))
        if (inside.count(he->pair()->face().idx()))
          lost += he->data().len;                    // every junction comes up twice, once from each side
    }
    sum.P0 = std::max(0.0, sum.P0 - lost);
    sum.shared += lost;
    sum.leaving = false;
    if (push.len() > 1e-6)                             // else they cancel, and the first one decides
      sum.n = push.unit();
    sum.vel = vel;
    sum.flow = flow;
    FH cell = _tissue.merge(cells, FaceKind::Cell, reason);
    if (!cell.valid())
      return false;
    cell->data() = sum;
    _tissue.update_geometry(cell);
    _events.cells_fused++;
    _version++;
    return true;
  }

  FH Topology::divide_cell(int id, const Vec* through, const Vec* direction, std::string& reason)
  {
    std::vector<FH> found;
    if (!find_cells({id}, found, reason))
      return FH();
    FH fh = found.front();
    if (fh->data().leaving)
    {
      reason = "This cell is being removed.";
      return FH();
    }

    // The cell as a polygon that starts at the origin
    std::vector<HE> side;
    std::vector<Vec> p;
    Vec at;
    for (HE he : _tissue.around(fh))
    {
      side.push_back(he);
      p.push_back(at);
      at += he->data().l;
    }
    const int n = static_cast<int>(p.size());
    auto after = [n](int k) { return (k + 1) % n; };

    double area2 = 0.0, xx = 0.0, yy = 0.0, xy = 0.0;
    Vec centre;
    for (int k = 0; k < n; k++)
    {
      const double c = cross(p[k], p[after(k)]);
      area2 += c;
      centre += c*(p[k] + p[after(k)]);
    }
    const double area = 0.5*area2;
    if (!(area > 16.0*min_length*min_length))
    {
      reason = "This cell is too small to divide.";
      return FH();
    }
    centre = (1.0/(3.0*area2))*centre;
    for (int k = 0; k < n; k++)
    {
      const Vec a = p[k] - centre, b = p[after(k)] - centre;
      const double c = cross(a, b);
      xx += c*(a.x*a.x + a.x*b.x + b.x*b.x);
      yy += c*(a.y*a.y + a.y*b.y + b.y*b.y);
      xy += 0.5*c*(2.0*a.x*a.y + a.x*b.y + b.x*a.y + 2.0*b.x*b.y);
    }
    const double long_axis = 0.5*std::atan2(2.0*xy, xx - yy);
    Vec along(-std::sin(long_axis), std::cos(long_axis)), start = centre;
    if (through && direction)
    {
      start = _tissue.box().min_image(*through - side[0]->from()->r);
      along = direction->unit();
    }

    // Where the line leaves the cell on either side of the starting point
    int hit[2] = {-1, -1};
    double where[2] = {0.0, 0.0}, best[2] = {std::numeric_limits<double>::max(), std::numeric_limits<double>::max()};
    int crossings = 0;
    for (int k = 0; k < n; k++)
    {
      const Vec l = side[k]->data().l, d = p[k] - start;
      const double off1 = cross(along, d), off2 = cross(along, d + l);
      if ((off1 > 0.0) == (off2 > 0.0))
        continue;
      const double s = off1/(off1 - off2), t = dot(along, d + s*l);
      const int i = t > 0.0;
      crossings += i;
      if (std::fabs(t) < best[i])
      {
        best[i] = std::fabs(t);
        hit[i] = k;
        where[i] = s;
      }
    }
    if (crossings % 2 == 0 || hit[0] < 0 || hit[1] < 0)
    {
      reason = through ? "The line does not run through the cell." : "This cell is too crooked to divide.";
      return FH();
    }

    // Keep away from the ends of a side, or the new junctions would be so short that they flip at once.
    const double gap = 1.2*new_length;
    for (int i = 0; i < 2; i++)
    {
      auto roomy = [&](int k) { return k != hit[1 - i] && side[k]->data().len > 2.0*gap; };
      double len = side[hit[i]]->data().len;
      if (!roomy(hit[i]))
      {
        const int before = (hit[i] + n - 1) % n, next = after(hit[i]);
        if (roomy(before) && (where[i] < 0.5 || !roomy(next)))
        {
          hit[i] = before;
          where[i] = 1.0;
        }
        else if (roomy(next))
        {
          hit[i] = next;
          where[i] = 0.0;
        }
        len = side[hit[i]]->data().len;
      }
      where[i] = len > 2.0*gap ? std::min(1.0 - gap/len, std::max(gap/len, where[i])) : 0.5;
    }

    // Area and corners of the part from the first cut to the second
    const Vec a = p[hit[0]] + where[0]*side[hit[0]]->data().l, b = p[hit[1]] + where[1]*side[hit[1]]->data().l;
    double part2 = cross(b, a);
    Vec last = a;
    int corners[2] = {0, 0};
    for (int k = after(hit[0]);; k = after(k))
    {
      part2 += cross(last, p[k]);
      last = p[k];
      corners[0] += _tissue.coordination(side[k]->from()) > 2;
      if (k == hit[1])
        break;
    }
    part2 += cross(last, b);
    corners[1] = _tissue.corners(fh) - corners[0];
    const double share = part2/area2;
    if (!(share > 0.1 && share < 0.9))
    {
      reason = "The line cuts off only a small piece of the cell.";
      return FH();
    }
    if ((corners[0] < 1 || corners[1] < 1) && !_tissue.on_outline(fh))
    {
      reason = "One of the two new cells would touch fewer than three others.";
      return FH();
    }

    _tissue.insert_vertex(side[hit[0]], where[0]);
    _tissue.insert_vertex(side[hit[1]], where[1]);
    FH fresh = _tissue.connect(side[hit[0]]->next(), side[hit[1]]->next());
    const auto parent = fh->data();
    auto inherit = [&](FH daughter, double fraction)
    {
      auto& d = daughter->data();
      d.type = parent.type;
      d.A0 = fraction*parent.A0;
      d.P0 = std::sqrt(fraction)*parent.P0;
      d.size = d.goal = fraction*parent.size;
      d.girth = std::sqrt(d.size);
      d.shared = 0.0;
      d.leaving = false;
      d.n = parent.n;
      d.vel = parent.vel;
      d.flow = parent.flow;
    };
    inherit(fresh, share);
    inherit(fh, 1.0 - share);
    _events.cells_divided++;
    _version++;
    return fresh;
  }

  FH Topology::add_cell(int id, double area, std::string& reason)
  {
    EH eh = _tissue.edge(id);
    if (!eh.valid() || eh->erased)
    {
      reason = "This junction no longer exists.";
      return FH();
    }
    HE he = eh->he()->face()->is_outside() ? eh->he() : eh->he()->pair();
    if (!he->face()->is_outside())
    {
      reason = "New cells can only be added at the edge of an open tissue.";
      return FH();
    }

    // The new cell takes this junction and a piece of the next one on either side.
    // That way three junctions meet at every vertex of it.
    HE before = he->prev(), next = he->next();
    const double size = std::sqrt(area), piece = 0.3*size;
    const double s1 = 1.0 - std::min(0.5, piece/before->data().len), s2 = std::min(0.5, piece/next->data().len);
    const Vec v = he->from()->r, w = he->to()->r;
    const Vec a = before->from()->r + s1*before->data().l, b = w + s2*next->data().l;
    Vec t = (b - a).unit();
    if (dot(t, he->data().l) <= 0.0)
      t = he->data().direction();
    const Vec outwards = t.ez_cross_v();
    const double half = 0.5*std::min(0.9*size, std::max(0.6*size, (b - a).len()));
    const Vec middle = 0.5*(a + b);

    auto distance = [](const Vec& r, const Vec& from, const Vec& l)
    {
      const double s = std::min(1.0, std::max(0.0, dot(r - from, l)/l.len2()));
      return (r - from - s*l).len();
    };
    for (double height : {1.0, 0.85, 0.7, 0.55, 0.4})
    {
      const Vec q = middle + half*t + height*size*outwards, r = middle - half*t + height*size*outwards;
      const std::vector<Vec> shape{a, v, w, b, q, r};
      double area2 = 0.0;
      bool fits = true;
      for (std::size_t i = 0; i < shape.size(); i++)
      {
        area2 += cross(shape[i], shape[(i + 1) % shape.size()]);
        for (std::size_t j = i + 2; j < shape.size(); j++)
          if (!(i == 0 && j == shape.size() - 1))
            fits = fits && !segments_cross(shape[i], shape[i + 1], shape[j], shape[(j + 1) % shape.size()]);
      }
      fits = fits && area2 > 0.8*area;
      for (HE o : _tissue.around(he->face()))
      {
        const Vec from = o->from()->r, l = o->data().l;
        fits = fits && distance(q, from, l) > 2.0*new_length && distance(r, from, l) > 2.0*new_length
               && !segments_cross(q, r, from, from + l);
        if (o != before && o != he && o != next)
          fits = fits && !segments_cross(b, q, from, from + l) && !segments_cross(r, a, from, from + l);
      }
      if (!fits)
        continue;

      _tissue.insert_vertex(before, s1);
      _tissue.insert_vertex(next, s2);
      FH cell = _tissue.connect(before->next(), next->next());
      cell->kind = FaceKind::Cell;
      HE top = cell->he();                           // from b to a
      VH corner = _tissue.insert_vertex(top, 0.3);
      corner->r = q;
      corner = _tissue.insert_vertex(top->next(), 0.5);
      corner->r = r;
      _tissue.update_geometry(cell);
      _tissue.update_geometry(cell->he()->pair()->face());
      _events.cells_added++;
      _version++;
      return cell;
    }
    reason = "There is no room for a new cell here.";
    return FH();
  }

}
