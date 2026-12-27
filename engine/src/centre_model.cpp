#include "centre_model.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "voronoi.hpp"

namespace webvm
{

  namespace
  {
    constexpr double flattest = 1e-9;      // a triangle with a smaller part of the area of a cell counts as turned over

    //! Centre of the circle through the origin, b and c.
    Vec circumcentre(const Vec& b, const Vec& c)
    {
      const double b2 = b.len2(), c2 = c.len2(), d = 2.0*cross(b, c);
      return Vec((b2*c.y - c2*b.y)/d, (c2*b.x - b2*c.x)/d);
    }
  }

  Vec CentreModel::Corner::centre() const { return circumcentre(d[1], d[2]); }

  CentreModel::Corner CentreModel::corner(VH vh)
  {
    HE he = vh->he();
    Corner c;
    c.cell[0] = he->face();
    c.cell[1] = he->prev()->pair()->face();
    c.cell[2] = he->pair()->face();
    for (int k = 1; k < 3; k++)
      c.d[k] = _tissue.box().min_image(c.cell[k]->data().centre - c.cell[0]->data().centre);
    c.twice_area = cross(c.d[1], c.d[2]);
    return c;
  }

  void CentreModel::place(VH vh)
  {
    const Corner c = corner(vh);
    vh->r = _tissue.box().wrap(c.cell[0]->data().centre + c.centre());
  }

  std::vector<FH> CentreModel::all()
  {
    std::vector<FH> cells;
    for (FH fh : _tissue.faces())
      cells.push_back(fh);
    return cells;
  }

  //! Is every vertex where the centres say?
  bool CentreModel::is_voronoi()
  {
    const double size2 = _tissue.box().area()/_tissue.num_faces();
    for (VH vh : _tissue.vertices())
    {
      if (_tissue.coordination(vh) != 3)
        return false;
      const Corner c = corner(vh);
      if (!(c.twice_area > flattest*size2) ||
          !(_tissue.box().min_image(c.cell[0]->data().centre + c.centre() - vh->r).len2() < 1e-16*size2))
        return false;
    }
    return true;
  }

  void CentreModel::start()
  {
    if (!_tissue.box().periodic())
      throw std::invalid_argument("The active vertex model needs a periodic tissue.");
    if (_tissue.box().tilt() != 0.0)
      throw std::invalid_argument("The active vertex model cannot take over a tissue that has been sheared.");
    for (FH fh : _tissue.faces())
      if (!fh->is_cell())
        throw std::invalid_argument("The active vertex model cannot have wounds. Let them close first.");
    if (!is_voronoi())
    {
      std::vector<Vec> old;
      for (FH fh : _tissue.faces())
      {
        old.push_back(fh->data().centre);
        fh->data().centre = fh->data().rc;
      }
      try
      {
        rebuild(all());
      }
      catch (const std::exception&)
      {
        std::size_t k = 0;
        for (FH fh : _tissue.faces())
          fh->data().centre = old[k++];
        throw std::invalid_argument("The active vertex model cannot take over this tissue.");
      }
    }
    _rebuilt = 0;
    enabled = true;
  }

  void CentreModel::gather()
  {
    for (VH vh : _tissue.vertices())
    {
      // With o the vertex and d the centres, both seen from the first centre, o follows from o.d1 = d1^2/2 and
      // o.d2 = d2^2/2. Writing the force on the vertex as l1 d1 + l2 d2 gives what each of the centres feels.
      const Corner c = corner(vh);
      const Vec o = c.centre(), f = vh->data().force;
      const double l1 = cross(f, c.d[2])/c.twice_area, l2 = cross(c.d[1], f)/c.twice_area;
      c.cell[0]->data().force += (l1 + l2)*o;
      c.cell[1]->data().force += l1*(c.d[1] - o);
      c.cell[2]->data().force += l2*(c.d[2] - o);
    }
  }

  double CentreModel::time_step(double friction, double dt, double furthest)
  {
    double strongest2 = 0.0;
    for (FH fh : _tissue.faces())
      strongest2 = std::max(strongest2, fh->data().force.len2());
    const double way = std::sqrt(strongest2)/friction*dt;
    return way > furthest ? dt*std::max(0.01, furthest/way) : dt;
  }

  std::string CentreModel::step(double friction, double temperature, double dt, double max_move, RNG& rng)
  {
    const double mu = 1.0/friction, noise = std::sqrt(2.0*temperature*mu/dt);
    if (noise*dt > 0.25*max_move)                                      // see IntegratorBrownian
      return "The noise is too strong for this time step.";
    double strongest2 = 0.0;
    _before.clear();
    for (FH fh : _tissue.faces())
    {
      auto& d = fh->data();
      _before.push_back(d.vel);
      d.vel = mu*d.force;
      strongest2 = std::max(strongest2, std::isfinite(d.vel.len2()) ? d.vel.len2() : HUGE_VAL);
    }
    std::string problem;
    if (!std::isfinite(strongest2))
      problem = "The force on a cell is not a finite number.";
    else if (std::sqrt(strongest2)*dt > max_move)
      problem = "The time step is too large: a cell would move too far in one step.";
    else
    {
      if (temperature > 0.0)
        for (FH fh : _tissue.faces())
        {
          const double nx = rng.gauss_rng(), ny = rng.gauss_rng();
          fh->data().vel += noise*Vec(nx, ny);
        }
      if (!move(dt))
        problem = "Two cells have run into each other. Try a smaller time step.";
    }
    std::size_t k = 0;                                                 // the velocity that is shown is an average, see Simulation
    for (FH fh : _tissue.faces())
      fh->data().vel = _before[k++];
    return problem;
  }

  bool CentreModel::move(double time)
  {
    std::vector<Vec> old;
    old.reserve(_tissue.num_faces());
    for (FH fh : _tissue.faces())
    {
      auto& d = fh->data();
      old.push_back(d.centre);
      d.centre = _tissue.box().wrap(d.centre + time*d.vel);
    }
    try
    {
      follow();
      return true;
    }
    catch (const std::exception&)
    {
      std::size_t k = 0;
      for (FH fh : _tissue.faces())
        fh->data().centre = old[k++];
      rebuild(all());
      return false;
    }
  }

  //! Put the vertices where they belong, now that the centres have moved.
  void CentreModel::follow()
  {
    const double size2 = _tissue.box().area()/_tissue.num_faces();
    bool sound = true;
    for (VH vh : _tissue.vertices())
    {
      const Corner c = corner(vh);
      if (!(c.twice_area > flattest*size2))
      {
        sound = false;                                                 // a centre has crossed the line between two others
        break;
      }
      vh->r = _tissue.box().wrap(c.cell[0]->data().centre + c.centre());
    }
    if (!sound || !flip())
      rebuild(all());
    _tissue.update_geometry();
  }

  //! Flip junctions until no circle through the centres around a vertex contains another centre. False if that fails.
  bool CentreModel::flip()
  {
    for (int round = 0; round < 100; round++)
    {
      bool any = false;
      for (EH eh : _tissue.edges())
      {
        HE he = eh->he();
        const Vec r = he->face()->data().centre;
        auto seen = [&](FH fh) { return _tissue.box().min_image(fh->data().centre - r); };
        const Vec b = seen(he->pair()->face()), c = seen(he->prev()->pair()->face()), d = seen(he->next()->pair()->face());
        if (d.len2() - 2.0*dot(circumcentre(b, c), d) >= -1e-12*b.len2())
          continue;
        if (_topology.flip_junction(eh.idx()) != T1Result::Done)
          return false;
        place(he->from());
        place(he->to());
        any = true;
      }
      if (!any)
        return true;
    }
    return false;
  }

  //! Work out all contacts from the centres. Only the given cells stay. If this throws, nothing has changed.
  void CentreModel::rebuild(const std::vector<FH>& cells)
  {
    std::vector<Vec> centres;
    for (FH fh : cells)
      centres.push_back(fh->data().centre);
    const Tessellation t = voronoi(centres, _tissue.box().lx(), _tissue.box().ly());
    _topology.rewire(cells, t.points, t.polygons);
    _rebuilt++;
    for (VH vh : _tissue.vertices())
      place(vh);
    _tissue.update_geometry();
  }

  void CentreModel::divided(const std::vector<FH>& parts)
  {
    for (FH fh : parts)
      fh->data().centre = fh->data().rc;
    rebuild(all());
  }

  void CentreModel::remove(const std::vector<FH>& cells)
  {
    std::vector<FH> rest;
    for (FH fh : _tissue.faces())
      if (std::find(cells.begin(), cells.end(), fh) == cells.end())
        rest.push_back(fh);
    rebuild(rest);
  }

}
