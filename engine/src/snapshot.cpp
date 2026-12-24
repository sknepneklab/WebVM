#include "snapshot.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace webvm
{

  void Snapshot::update_connectivity(Simulation& sim)
  {
    Tissue& t = sim.tissue();
    cell_id.clear();
    cell_kind.clear();
    cell_leaving.clear();
    cell_type.clear();
    cell_start.assign(1, 0);
    cell_vertices.clear();
    junction_id.clear();
    junction_vertices.clear();
    junction_cells.clear();
    std::vector<int> place;
    for (FH fh : t.faces())
    {
      if (fh.idx() >= static_cast<int>(place.size()))
        place.resize(fh.idx() + 1, -1);
      if (fh->is_outside())
        continue;
      place[fh.idx()] = static_cast<int>(cell_id.size());
      cell_id.push_back(fh.idx());
      cell_kind.push_back(fh->is_wound() ? 1 : 0);
      cell_leaving.push_back(fh->is_cell() && fh->data().leaving ? 1 : 0);
      cell_type.push_back(fh->data().type);
      for (HE he : t.around(fh))
        cell_vertices.push_back(he->from().idx());
      cell_start.push_back(static_cast<std::int32_t>(cell_vertices.size()));
    }
    for (EH eh : t.edges())
    {
      HE he = eh->he();
      junction_id.push_back(eh.idx());
      junction_vertices.push_back(he->from().idx());
      junction_vertices.push_back(he->to().idx());
      junction_cells.push_back(place[he->face().idx()]);
      junction_cells.push_back(place[he->pair()->face().idx()]);
    }
  }

  void Snapshot::update_positions(Simulation& sim)
  {
    for (VH vh : sim.tissue().vertices())
    {
      const std::size_t i = 2*vh.idx();
      if (positions.size() < i + 2)
        positions.resize(i + 2, 0.0f);
      positions[i] = static_cast<float>(vh->r.x);
      positions[i + 1] = static_cast<float>(vh->r.y);
    }
    centres.clear();
    for (int id : cell_id)
    {
      const Vec rc = sim.tissue().face(id)->data().rc;
      centres.push_back(static_cast<float>(rc.x));
      centres.push_back(static_cast<float>(rc.y));
    }
  }

  void Snapshot::cell_vectors(Simulation& sim, const std::string& name, std::vector<float>& out) const
  {
    out.clear();
    const bool direction = name == "direction";
    if (!direction && name != "velocity")
      throw std::invalid_argument("Unknown vector: " + name);
    for (int id : cell_id)
    {
      FH fh = sim.tissue().face(id);
      const Vec v = !fh->is_cell() ? Vec() : direction ? fh->data().n : fh->data().vel;
      out.push_back(static_cast<float>(v.x));
      out.push_back(static_cast<float>(v.y));
    }
  }

  void Snapshot::cell_values(Simulation& sim, const std::string& name, std::vector<float>& out) const
  {
    out.clear();
    for (int id : cell_id)
    {
      FH fh = sim.tissue().face(id);
      const auto& d = fh->data();
      double v = std::numeric_limits<double>::quiet_NaN();
      if (name == "area")
        v = d.area;
      else if (name == "perimeter")
        v = d.perim;
      else if (name == "shape")
        v = d.area > 0.0 ? d.perim/std::sqrt(d.area) : v;
      else if (name == "sides")
        v = fh->nsides;
      else if (name == "pressure")
        v = fh->is_cell() ? -0.5*d.stress.trace() : v;
      else if (name == "shear")
        v = fh->is_cell() ? std::hypot(0.5*(d.stress.xx - d.stress.yy), d.stress.xy) : v;
      else if (name == "energy")
        v = fh->is_cell() ? sim.forces().energy(fh) : v;
      else if (name == "speed")
        v = fh->is_cell() ? d.vel.len() : v;
      else if (name == "direction")
        v = fh->is_cell() ? std::atan2(d.n.y, d.n.x)*180.0/M_PI : v;
      else
        throw std::invalid_argument("Unknown cell quantity: " + name);
      out.push_back(static_cast<float>(v));
    }
  }

  void Snapshot::junction_values(Simulation& sim, const std::string& name, std::vector<float>& out) const
  {
    out.clear();
    for (int id : junction_id)
    {
      EH eh = sim.tissue().edge(id);
      if (name == "length")
        out.push_back(static_cast<float>(eh->he()->data().len));
      else if (name == "tension")
        out.push_back(static_cast<float>(eh->data().tension));
      else
        throw std::invalid_argument("Unknown junction quantity: " + name);
    }
  }

}
