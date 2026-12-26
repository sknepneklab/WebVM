#include "graner.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  namespace
  {
    //! Symmetric part of the product a b.
    SymTensor symmetric_product(const SymTensor& a, const SymTensor& b)
    {
      return {a.xx*b.xx + a.xy*b.xy, 0.5*(a.xx*b.xy + a.xy*b.yy + a.xy*b.xx + a.yy*b.xy), a.xy*b.xy + a.yy*b.yy};
    }

    bool invert(const SymTensor& t, SymTensor& inverse)
    {
      const double det = t.xx*t.yy - t.xy*t.xy;
      if (!(det > 1e-12*t.trace()*t.trace()))
        return false;
      inverse = SymTensor{t.yy/det, -t.xy/det, t.xx/det};
      return true;
    }
  }

  LinkSums& LinkSums::operator+=(const LinkSums& s)
  {
    before += s.before;
    after += s.after;
    n_before += s.n_before;
    n_after += s.n_after;
    cxx += s.cxx;
    cxy += s.cxy;
    cyx += s.cyx;
    cyy += s.cyy;
    changed += s.changed;
    return *this;
  }

  LinkSums& LinkSums::operator*=(double c)
  {
    for (SymTensor* t : {&before, &after, &changed})
      *t = c*(*t);
    for (double* x : {&n_before, &n_after, &cxx, &cxy, &cyx, &cyy})
      *x *= c;
    return *this;
  }

  SymTensor LinkSums::strain(double cell_area) const
  {
    if (!(n_after > 0.0))
      return SymTensor();
    const SymTensor m = (1.0/n_after)*after;
    const double mean = 0.5*m.trace(), spread = std::hypot(0.5*(m.xx - m.yy), m.xy);
    if (!(mean - spread > 1e-12*mean))
      return SymTensor();
    // In a honeycomb with cells of area A neighbours are a distance a apart, a^2 = 2A/sqrt(3), and M = a^2/2.
    const double rest = cell_area/std::sqrt(3.0);
    const double l1 = 0.5*std::log((mean + spread)/rest), l2 = 0.5*std::log((mean - spread)/rest);
    const double iso = 0.5*(l1 + l2), c = spread > 0.0 ? 0.5*(l1 - l2)/spread : 0.0;
    const double d = 0.5*c*(m.xx - m.yy);
    return {iso + d, c*m.xy, iso - d};
  }

  SymTensor LinkSums::total_rate() const
  {
    SymTensor inverse;
    if (!(n_before > 0.0) || !invert((1.0/n_before)*before, inverse))
      return SymTensor();
    const double w = 1.0/links();
    // Symmetric part of M^-1 C, where C need not be symmetric
    return {w*(inverse.xx*cxx + inverse.xy*cyx),
            0.5*w*(inverse.xx*cxy + inverse.xy*cyy + inverse.xy*cxx + inverse.yy*cyx),
            w*(inverse.xy*cxy + inverse.yy*cyy)};
  }

  double LinkSums::rotation_rate() const
  {
    SymTensor inverse;
    if (!(n_before > 0.0) || !invert((1.0/n_before)*before, inverse))
      return 0.0;
    const double w = 1.0/links();
    // M^-1 C is the transpose of the velocity gradient, so its xy component is dvy/dx.
    return 0.5*w*((inverse.xx*cxy + inverse.xy*cyy) - (inverse.xy*cxx + inverse.yy*cyx));
  }

  SymTensor LinkSums::rearrangement_rate() const
  {
    SymTensor inverse;
    if (!(n_before > 0.0) || !invert((1.0/n_before)*before, inverse))
      return SymTensor();
    return (-0.5/links())*symmetric_product(inverse, changed);
  }

  bool Graner::surrounded(Tissue& tissue, FH fh)
  {
    for (HE he : tissue.around(fh))
      if (!he->pair()->face()->is_cell())
        return false;
    return true;
  }

  LinkSums Graner::links(Tissue& tissue, FH fh)
  {
    LinkSums s;
    for (HE he : tissue.around(fh))
    {
      FH other = he->pair()->face();
      if (!other->is_cell())
        continue;
      s.after += outer(tissue.box().min_image(other->data().rc - fh->data().rc));
      s.n_after += 1.0;
    }
    return s;
  }

  void Graner::record(Tissue& tissue, State& state)
  {
    state.uid.clear();
    state.start.clear();
    state.link.clear();
    for (FH fh : tissue.faces())
    {
      if (!fh->is_cell())
        continue;
      state.uid.resize(fh.idx() + 1, 0);
      state.start.resize(fh.idx() + 1, static_cast<int>(state.link.size()));
      state.uid[fh.idx()] = fh->uid;
      for (HE he : tissue.around(fh))
      {
        FH other = he->pair()->face();
        if (other->is_cell())
          state.link.push_back({other->uid, tissue.box().min_image(other->data().rc - fh->data().rc)});
      }
    }
    state.start.push_back(static_cast<int>(state.link.size()));
  }

  void Graner::start(Tissue& tissue, double cell_area)
  {
    _cell_area = cell_area;
    _sums.clear();
    _sums_uid.clear();
    _ready = false;
    _all = _active = History();
    skip(tissue);
  }

  void Graner::skip(Tissue& tissue)
  {
    record(tissue, _before);
    _strain_before = tissue.box().strain();
    _since = 0.0;
  }

  void Graner::step(Tissue& tissue, double dt)
  {
    _since += dt;
    if (_since >= interval - 0.5*dt || std::fabs(tissue.box().strain() - _strain_before) > 0.999*strain)
      compare(tissue);
  }

  void Graner::compare(Tissue& tissue)
  {
    if (!(_since > 0.0))
      return;
    State now;
    record(tissue, now);
    _sums.resize(now.uid.size());
    _sums_uid.resize(now.uid.size(), 0);
    const double keep = memory > 0.0 ? std::exp(-_since/memory) : 0.0;
    LinkSums all, active;
    for (std::size_t k = 0; k < now.uid.size(); k++)
    {
      if (_sums_uid[k] != now.uid[k])
      {
        _sums[k] = LinkSums();
        _sums_uid[k] = 0;
      }
      if (now.uid[k] == 0 || k >= _before.uid.size() || now.uid[k] != _before.uid[k])
        continue;
      LinkSums s;
      const Link *a = _before.link.data() + _before.start[k], *a_end = _before.link.data() + _before.start[k + 1];
      const Link *b = now.link.data() + now.start[k], *b_end = now.link.data() + now.start[k + 1];
      s.n_before = static_cast<double>(a_end - a);
      s.n_after = static_cast<double>(b_end - b);
      for (const Link* p = a; p != a_end; p++)
      {
        s.before += outer(p->l);
        const Link* q = std::find_if(b, b_end, [p](const Link& link) { return link.to == p->to; });
        if (q == b_end)
        {
          s.changed += (-1.0/_since)*outer(p->l);
          continue;
        }
        const Vec l = 0.5*(p->l + q->l), d = (1.0/_since)*(q->l - p->l);
        s.cxx += l.x*d.x;
        s.cxy += l.x*d.y;
        s.cyx += l.y*d.x;
        s.cyy += l.y*d.y;
      }
      for (const Link* q = b; q != b_end; q++)
      {
        s.after += outer(q->l);
        if (std::none_of(a, a_end, [q](const Link& link) { return link.to == q->to; }))
          s.changed += (1.0/_since)*outer(q->l);
      }
      _sums[k] *= keep;
      _sums[k] += s;
      _sums_uid[k] = now.uid[k];
      FH fh = tissue.face(static_cast<int>(k));
      if (!surrounded(tissue, fh))
        continue;
      all += s;
      if (fh->data().type != 0)
        active += s;
    }
    _ready = true;
    add(_all, all, _since);
    add(_active, active, _since);
    std::swap(_before, now);
    _strain_before = tissue.box().strain();
    _since = 0.0;
  }

  void Graner::add(History& h, const LinkSums& s, double dt) const
  {
    if (!(s.n_before > 0.0) || !(s.n_after > 0.0))
      return;
    if (!h.begun)
    {
      LinkSums first;
      first.after = s.before;
      first.n_after = s.n_before;
      h.first = first.strain(_cell_area);
      h.begun = true;
    }
    h.total += dt*s.total_rate();
    h.rearranged += dt*s.rearrangement_rate();
    h.strain = s.strain(_cell_area);
    h.strain += -1.0*h.first;
  }

  const LinkSums* Graner::sums(FH fh) const
  {
    const std::size_t k = fh.idx();
    return k < _sums.size() && _sums_uid[k] == fh->uid ? &_sums[k] : nullptr;
  }

}
