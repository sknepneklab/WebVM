#include "constraints.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  namespace
  {
    constexpr int sweeps = 30;              // constraints can share a vertex, so go over them until they agree
    constexpr double reach = 10.0;          // pairs are listed up to this distance, in units of min_length

    //! Where on a side the point nearest to p lies (0 to 1), and the vector from there to p.
    double nearest(const Vec& a_to_p, const Vec& l, Vec& d)
    {
      const double l2 = l.len2();
      const double s = l2 > 0.0 ? std::min(1.0, std::max(0.0, dot(a_to_p, l)/l2)) : 0.0;
      d = a_to_p - s*l;
      return s;
    }

    double mobility(VH vh) { return vh->fixed ? 0.0 : 1.0; }
  }

  // The list stays valid until vertices have moved far enough for a pair that is not on it to touch.
  void Constraints::find_pairs(Tissue& tissue, double cutoff)
  {
    _pairs.clear();
    std::vector<HE> side;
    std::vector<Vec> at;
    for (FH fh : tissue.faces())
    {
      side.clear();
      at.clear();
      Vec r;
      for (HE he : tissue.around(fh))
      {
        side.push_back(he);
        at.push_back(r);
        r += he->data().l;
      }
      const std::size_t n = side.size();
      for (std::size_t j = 0; j < n; j++)
      {
        const Vec l = side[j]->data().l;
        const double range = side[j]->data().len + cutoff;
        for (std::size_t i = 0; i < n; i++)
        {
          const Vec ap = at[i] - at[j];
          if (i == j || i == (j + 1) % n || ap.len2() > range*range)
            continue;
          Vec d;
          nearest(ap, l, d);
          if (d.len2() < cutoff*cutoff)
            _pairs.push_back({side[i]->from(), side[j]});
        }
      }
    }
    _drift = 0.0;
    _stale = false;
  }

  void Constraints::apply(Tissue& tissue, double dt)
  {
    if (!enabled || !(min_length > 0.0))
      return;
    const double cutoff = reach*min_length;
    if (_stale || 2.0*_drift > cutoff - min_length)
      find_pairs(tissue, cutoff);

    double fastest2 = 0.0;
    for (VH vh : tissue.vertices())
      fastest2 = std::max(fastest2, vh->data().vel.len2());
    const double limit = 0.9*min_length;
    const double near = limit + 2.0*std::sqrt(fastest2)*dt;       // anything further apart cannot reach the limit in this step

    //! How fast a gap may close. Below the limit the answer is negative: the gap has to open again.
    auto allowed = [&](double gap) { return (gap > limit ? 1.0 : 0.2)*(gap - limit)/dt; };

    struct Held
    {
      VH a, b;
      Vec t;
      double closing;
    };
    struct Contact
    {
      VH p, a, b;
      double s;
      Vec n;
      double closing;
    };
    std::vector<Held> held;
    std::vector<Contact> contacts;
    for (EH eh : tissue.edges())
    {
      HE he = eh->he();
      const double len = he->data().len;
      if (len < near && len > 0.0)
        held.push_back({he->from(), he->to(), he->data().direction(), allowed(len)});
    }
    for (const Pair& pair : _pairs)
    {
      HE side = pair.side;
      Vec d;
      const double s = nearest(tissue.box().min_image(pair.p->r - side->from()->r), side->data().l, d);
      // A face lies on the left of its sides. A vertex on the right has either crossed the side, as can happen
      // in a flip, and must be free to come back, or it belongs to a pinch that concerns another face.
      if (cross(side->data().l, d) <= 0.0)
        continue;
      const double gap = d.len();
      if (gap < near)
        contacts.push_back({pair.p, side->from(), side->to(), s, d.unit(), allowed(gap)});
    }

    for (int sweep = 0; sweep < sweeps; sweep++)
    {
      double worst = 0.0;
      for (Held& k : held)
      {
        const double wa = mobility(k.a), wb = mobility(k.b);
        const double excess = dot(k.a->data().vel - k.b->data().vel, k.t) - k.closing;
        if (excess <= 0.0 || wa + wb == 0.0)
          continue;
        const double c = excess/(wa + wb);
        k.a->data().vel -= (c*wa)*k.t;
        k.b->data().vel += (c*wb)*k.t;
        worst = std::max(worst, excess);
      }
      for (Contact& k : contacts)
      {
        const double sa = 1.0 - k.s, sb = k.s;
        const double wp = mobility(k.p), wa = mobility(k.a)*sa, wb = mobility(k.b)*sb;
        const double excess = dot(sa*k.a->data().vel + sb*k.b->data().vel - k.p->data().vel, k.n) - k.closing;
        const double w = wp + wa*sa + wb*sb;
        if (excess <= 0.0 || w == 0.0)
          continue;
        const double c = excess/w;
        k.p->data().vel += (c*wp)*k.n;
        k.a->data().vel -= (c*wa)*k.n;
        k.b->data().vel -= (c*wb)*k.n;
        worst = std::max(worst, excess);
      }
      if (worst*dt < 1e-3*min_length)
        break;
    }
  }

}
