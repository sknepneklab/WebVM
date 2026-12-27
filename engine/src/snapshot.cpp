#include "snapshot.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>

#include "order.hpp"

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
    seeds.clear();
    for (int id : cell_id)
    {
      const auto& d = sim.tissue().face(id)->data();
      centres.insert(centres.end(), {static_cast<float>(d.rc.x), static_cast<float>(d.rc.y)});
      if (sim.centre_model().enabled)
        seeds.insert(seeds.end(), {static_cast<float>(d.centre.x), static_cast<float>(d.centre.y)});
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
    std::unique_ptr<FlowField> flow;
    if (name == "divergence" || name == "rotation")
      flow = std::make_unique<FlowField>(sim.tissue(), sim.flow(), flow_width*sim.cell_size());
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
      else if (name == "type")
        v = fh->is_cell() ? d.type : v;
      else if (name == "alignment")
        v = fh->is_cell() ? 2.0*std::hypot(0.5*(d.Q.xx - d.Q.yy), d.Q.xy) : v;
      else if (name == "myosin")
      {
        if (fh->is_cell())
        {
          double sum = 0.0;
          for (HE he : sim.tissue().around(fh))
            sum += he->data().len*std::max(0.0, he->data().myo);
          v = d.perim > 0.0 ? sum/d.perim : 0.0;
        }
      }
      else if (flow)
      {
        if (fh->is_cell())
        {
          const auto s = flow->at(d.rc);
          v = name == "divergence" ? s.divergence : s.rotation;
        }
      }
      else
        throw std::invalid_argument("Unknown cell quantity: " + name);
      out.push_back(static_cast<float>(v));
    }
  }

  void Snapshot::order(Simulation& sim, double radius, std::vector<float>& out) const
  {
    Tissue& t = sim.tissue();
    std::vector<PAtic> averages;
    if (radius > 0.0)
    {
      std::vector<Vec> centres_now;
      for (int id : cell_id)
        centres_now.push_back(t.face(id)->data().rc);
      averages = OrderField(t).averages(centres_now, radius);
    }
    out.clear();
    for (std::size_t k = 0; k < cell_id.size(); k++)
    {
      FH fh = t.face(cell_id[k]);
      const PAtic order = !averages.empty() ? averages[k] : fh->is_cell() ? shape_order(t, fh) : PAtic();
      for (const auto& v : order.value)
      {
        out.push_back(fh->is_cell() ? static_cast<float>(v.real()) : std::numeric_limits<float>::quiet_NaN());
        out.push_back(fh->is_cell() ? static_cast<float>(v.imag()) : std::numeric_limits<float>::quiet_NaN());
      }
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
      else if (name == "myosin")
      {
        double sum = 0.0;
        int n = 0;
        for (HE he : {eh->he(), eh->he()->pair()})
          if (he->face()->is_cell())
          {
            sum += std::max(0.0, he->data().myo);
            n++;
          }
        out.push_back(static_cast<float>(n > 0 ? sum/n : 0.0));
      }
      else
        throw std::invalid_argument("Unknown junction quantity: " + name);
    }
  }

  namespace
  {
    //! The smallest rectangle around all vertices, or the periodic box.
    void frame(Simulation& sim, Vec& low, Vec& high)
    {
      const Box& box = sim.tissue().box();
      if (box.periodic())
      {
        high = Vec(0.5*box.lx(), 0.5*box.ly());
        low = -high;
        return;
      }
      low = Vec(1e300, 1e300);
      high = -low;
      for (VH vh : sim.tissue().vertices())
      {
        low = Vec(std::min(low.x, vh->r.x), std::min(low.y, vh->r.y));
        high = Vec(std::max(high.x, vh->r.x), std::max(high.y, vh->r.y));
      }
    }
  }

  void Snapshot::tensors(Simulation& sim, const std::string& name, double size, std::vector<float>& out)
  {
    enum class What { Stress, Active, Viscous, Strain, Rate, Rearrangement };
    const What what = name == "stress" ? What::Stress : name == "active" ? What::Active : name == "viscous" ? What::Viscous : name == "strain" ? What::Strain :
                      name == "rate" ? What::Rate : name == "rearrangement" ? What::Rearrangement
                      : throw std::invalid_argument("Unknown tensor: " + name);
    out.clear();
    Tissue& t = sim.tissue();
    const double area0 = sim.graner().cell_area();
    if ((what == What::Rate || what == What::Rearrangement) && !sim.graner().ready())
      return;

    struct Square
    {
      SymTensor sum;
      double weight = 0.0;
      LinkSums links;
      Vec r;
      int cells = 0;
    };
    auto write = [&](const Vec& r, const Square& s)
    {
      SymTensor v;
      switch (what)
      {
        case What::Strain:        v = s.links.strain(area0); break;
        case What::Rate:          v = s.links.total_rate(); break;
        case What::Rearrangement: v = s.links.rearrangement_rate(); break;
        default:                  v = s.weight > 0.0 ? (1.0/s.weight)*s.sum : SymTensor();
      }
      for (double x : {r.x, r.y, v.xx, v.xy, v.yy})
        out.push_back(static_cast<float>(x));
    };

    Vec low, high;
    frame(sim, low, high);
    int nx = 1, ny = 1;
    if (size > 0.0)
    {
      nx = std::max(1, std::min(500, static_cast<int>(std::lround((high.x - low.x)/size))));
      ny = std::max(1, std::min(500, static_cast<int>(std::lround((high.y - low.y)/size))));
    }
    const double dx = (high.x - low.x)/nx, dy = (high.y - low.y)/ny;
    std::vector<Square> squares(size > 0.0 ? nx*ny : 0);
    for (FH fh : t.faces())
    {
      if (!fh->is_cell())
        continue;
      const auto& d = fh->data();
      Square one;
      one.cells = 1;
      if (what == What::Stress || what == What::Active || what == What::Viscous)
      {
        one.weight = std::max(0.0, d.area);
        one.sum = one.weight*(what == What::Stress ? d.stress : what == What::Viscous ? d.viscous : d.leaving ? SymTensor() : -sim.forces().get("nematic").get("zeta", d.type)*d.Q);
      }
      else
      {
        if (!Graner::surrounded(t, fh))
          continue;
        if (what == What::Strain)
          one.links = Graner::links(t, fh);
        else if (const LinkSums* sums = sim.graner().sums(fh))
          one.links = *sums;
        else
          continue;
      }
      if (!(size > 0.0))
      {
        write(d.rc, one);
        continue;
      }
      const int i = std::min(nx - 1, std::max(0, static_cast<int>((d.rc.x - low.x)/dx)));
      const int j = std::min(ny - 1, std::max(0, static_cast<int>((d.rc.y - low.y)/dy)));
      Square& s = squares[j*nx + i];
      s.sum += one.sum;
      s.weight += one.weight;
      s.links += one.links;
      s.r += d.rc;
      s.cells++;
    }
    for (const Square& s : squares)
      if (s.cells >= 2)
        write((1.0/s.cells)*s.r, s);                 // in the middle of its cells, so that bars do not stick out of the tissue
  }

  void Snapshot::state(Simulation& sim, State& out)
  {
    Tissue& t = sim.tissue();
    out = State();
    std::vector<int> place;
    for (VH vh : t.vertices())
    {
      place.resize(vh.idx() + 1, -1);
      place[vh.idx()] = static_cast<int>(out.fixed.size());
      out.r.insert(out.r.end(), {vh->r.x, vh->r.y});
      out.fixed.push_back(vh->fixed);
    }
    out.start.push_back(0);
    for (FH fh : t.faces())
    {
      const auto& d = fh->data();
      out.kind.push_back(fh->is_cell() ? 0 : fh->is_wound() ? 1 : 2);
      out.type.push_back(d.type);
      out.A0.push_back(fh->is_cell() ? d.A0 : 0.0);
      out.P0.push_back(fh->is_cell() ? d.P0 : 0.0);
      out.direction.insert(out.direction.end(), {d.n.x, d.n.y});
      if (sim.centre_model().enabled)
        out.seed.insert(out.seed.end(), {d.centre.x, d.centre.y});
      for (HE he : t.around(fh))
      {
        out.vertices.push_back(place[he->from().idx()]);
        out.myosin.push_back(fh->is_cell() ? std::max(0.0, he->data().myo) : 0.0);
      }
      out.start.push_back(static_cast<int>(out.vertices.size()));
    }
  }

  void Snapshot::flow_grid(Simulation& sim, double spacing, double width, FlowGrid& out)
  {
    if (!(spacing > 0.0) || !(width > 0.0))
      throw std::invalid_argument("The spacing and the width must be positive.");
    Vec low, high;
    frame(sim, low, high);
    const FlowField field(sim.tissue(), sim.flow(), width);
    const bool periodic = sim.tissue().box().periodic();
    // In a periodic box the nodes lie in the middle of equal squares; around an open tissue there is one node beyond the edge.
    out.nx = std::max(1, std::min(400, static_cast<int>(std::ceil((high.x - low.x)/spacing)) + (periodic ? 0 : 1)));
    out.ny = std::max(1, std::min(400, static_cast<int>(std::ceil((high.y - low.y)/spacing)) + (periodic ? 0 : 1)));
    out.dx = periodic ? (high.x - low.x)/out.nx : spacing;
    out.dy = periodic ? (high.y - low.y)/out.ny : spacing;
    out.x0 = 0.5*(low.x + high.x) - 0.5*(out.nx - 1)*out.dx;
    out.y0 = 0.5*(low.y + high.y) - 0.5*(out.ny - 1)*out.dy;
    out.v.clear();
    for (int j = 0; j < out.ny; j++)
      for (int i = 0; i < out.nx; i++)
      {
        const auto s = field.at(Vec(out.x0 + i*out.dx, out.y0 + j*out.dy));
        out.v.push_back(s.inside ? static_cast<float>(s.v.x) : std::numeric_limits<float>::quiet_NaN());
        out.v.push_back(s.inside ? static_cast<float>(s.v.y) : std::numeric_limits<float>::quiet_NaN());
      }
  }

}
