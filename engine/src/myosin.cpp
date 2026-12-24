#include "myosin.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  double Myosin::along(double cosine) const
  {
    double result = 1.0;
    for (int k = 0; k < power; k += 2)
      result *= cosine*cosine;
    return result;
  }

  //! The stress that sets the axis.
  SymTensor Myosin::felt(FH fh) const
  {
    SymTensor s = fh->data().stress;
    if (viscous)
      s += fh->data().viscous;
    return s;
  }

  void Myosin::start(Tissue& tissue, Start how)
  {
    for (FH fh : tissue.faces())
      for (HE he : tissue.around(fh))
      {
        const double most = fh->is_cell() ? m0[fh->data().type] : 0.0;
        he->data().myo = most*(how == Start::AlongX ? along(he->data().direction().x) : 0.5);
      }
    reset();
  }

  bool Myosin::unfilled(Tissue& tissue)
  {
    for (EH eh : tissue.edges())
      if (eh->he()->data().myo < 0.0 || eh->he()->pair()->data().myo < 0.0)
        return true;
    return false;
  }

  void Myosin::fill(Tissue& tissue)
  {
    for (EH eh : tissue.edges())
      for (HE he : {eh->he(), eh->he()->pair()})
      {
        if (he->data().myo >= 0.0)
          continue;
        FH fh = he->face();
        const double most = fh->is_cell() ? m0[fh->data().type] : 0.0;
        he->data().myo = most > 0.0 ? most*along(dot(he->data().direction(), felt(fh).axis())) : 0.0;
      }
  }

  void Myosin::find_neighbours(Tissue& tissue)
  {
    _cell.clear();
    _start.assign(1, 0);
    _near.clear();
    std::vector<int> seen, queue;                    // seen holds the last cell that came past
    for (FH fh : tissue.faces())
    {
      const int type = fh->data().type;
      if (!fh->is_cell() || !(m0[type] > 0.0))
        continue;
      queue.assign(1, fh.idx());
      auto visit = [&](int id)
      {
        if (id >= static_cast<int>(seen.size()))
          seen.resize(id + 1, -1);
        const bool first = seen[id] != fh.idx();
        seen[id] = fh.idx();
        return first;
      };
      visit(fh.idx());
      std::size_t next = 0;
      for (int shell = 0; shell < shells; shell++)
        for (const std::size_t end = queue.size(); next < end; next++)
          for (HE he : tissue.around(tissue.face(queue[next])))
          {
            FH other = he->pair()->face();
            if (other->is_cell() && visit(other.idx()))
              queue.push_back(other.idx());
          }
      for (int id : queue)
        if (tissue.face(id)->data().type == type)
          _near.push_back(id);
      _cell.push_back(fh.idx());
      _start.push_back(static_cast<int>(_near.size()));
    }
  }

  void Myosin::step(Tissue& tissue, double dt, std::uint32_t version)
  {
    if (!_known || version != _version || shells != _shells)
    {
      find_neighbours(tissue);
      _known = true;
      _version = version;
      _shells = shells;
    }
    const double rate = tau > dt ? dt/tau : 1.0;
    for (std::size_t k = 0; k < _cell.size(); k++)
    {
      SymTensor sum;
      for (int i = _start[k]; i < _start[k + 1]; i++)
        sum += felt(tissue.face(_near[i]));
      const Vec n = sum.axis();
      FH fh = tissue.face(_cell[k]);
      const double most = m0[fh->data().type];
      for (HE he : tissue.around(fh))
      {
        double& m = he->data().myo;
        m = std::max(0.0, m);
        m += rate*(most*along(dot(he->data().direction(), n)) - m);
      }
    }
  }

}
