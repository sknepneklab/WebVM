#include "driver.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  bool JunctionDriver::start(Tissue& tissue, int id, double speed, std::string& reason)
  {
    EH eh = tissue.edge(id);
    if (!eh.valid() || eh->erased)
    {
      reason = "This junction no longer exists.";
      return false;
    }
    if (!(speed > 0.0) || !std::isfinite(speed))
    {
      reason = "The speed must be positive.";
      return false;
    }
    const T1Result allowed = tissue.can_T1(eh);
    if (allowed != T1Result::Done)
    {
      reason = explain(allowed);
      return false;
    }
    HE he = eh->he();
    _edge = id;
    _uid = eh->uid;
    _cell[0] = he->face().idx();
    _cell[1] = he->pair()->face().idx();
    _cell[2] = he->prev()->pair()->face().idx();
    _cell[3] = he->next()->pair()->face().idx();
    _speed = speed;
    _full = he->data().len;
    _last = -_full;
    _growing_for = 0.0;
    _wanted_to_grow = false;
    _phase = Phase::Shrinking;
    return true;
  }

  double JunctionDriver::progress(Tissue& tissue) const
  {
    if (!active())
      return _last;
    const double len = tissue.edge(_edge)->he()->data().len;
    return _phase == Phase::Shrinking ? -len : len;
  }

  void JunctionDriver::apply(Tissue& tissue)
  {
    if (!active())
      return;
    HE he = tissue.edge(_edge)->he();
    VH a = he->from(), b = he->to();
    const Vec t = he->data().direction();
    const double wanted = _phase == Phase::Shrinking ? -_speed : _speed;
    _free = dot(b->data().vel - a->data().vel, t);
    const double extra = 0.5*(wanted - _free);
    a->data().vel -= extra*t;
    b->data().vel += extra*t;
  }

  bool JunctionDriver::step(Tissue& tissue, Topology& topology, double dt)
  {
    if (!active())
      return false;
    EH eh = tissue.edge(_edge);
    if (eh->erased || eh->uid != _uid)
    {
      _phase = Phase::Failed;            // it disappeared, for example because a cell next to it was removed
      return false;
    }
    const double len = eh->he()->data().len;
    if (_phase == Phase::Growing)
    {
      _last = len;
      _growing_for += dt;
      _wanted_to_grow = _wanted_to_grow || _free > 0.0;
      const bool at_rest = _wanted_to_grow && _free <= 0.0 && len > 2.0*topology.min_length;
      // In a crowded tissue the constraints can stop it from growing at all.
      if (at_rest || len >= _full || _growing_for*_speed > 3.0*_full)
        _phase = Phase::Done;
      return false;
    }
    _last = -len;
    if (len >= topology.min_length)
      return false;
    // The neighbourhood may have changed since the start, so the flip can still be refused.
    if (topology.flip_junction(_edge) != T1Result::Done)
    {
      _phase = Phase::Failed;
      return false;
    }
    _phase = Phase::Growing;
    return true;
  }

}
