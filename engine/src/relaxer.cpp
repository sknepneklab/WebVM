#include "relaxer.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  namespace
  {
    // As in AJM and in the original paper
    constexpr double alpha_start = 0.1, alpha_shrink = 0.99, faster = 1.1, slower = 0.5;
    constexpr int wait = 5;
  }

  void Relaxer::start(Tissue& tissue, double stiffness, double cell_size)
  {
    _stiffness = stiffness;
    _force_scale = stiffness*cell_size;
    _most_dt = 0.5/std::sqrt(stiffness);
    _dt = 0.2*_most_dt;
    _alpha = alpha_start;
    _uphill_ago = _count = 0;
    _at_rest = false;
    for (VH vh : tissue.vertices())
      vh->data().vel = Vec();
  }

  //! From the sum of the squares of n forces
  bool Relaxer::judge(double sum, int n)
  {
    _force = n > 0 ? std::sqrt(sum/n)/_force_scale : 0.0;
    _at_rest = _force < tolerance;
    return _at_rest || _count >= most;
  }

  bool Relaxer::done(Tissue& tissue, Constraints& constraints)
  {
    // Take away the part of the force that the constraints would not let act in the coming step.
    int most_id = -1;
    for (VH vh : tissue.vertices())
      most_id = std::max(most_id, vh.idx());
    _vel.resize(most_id + 1);
    for (VH vh : tissue.vertices())
    {
      auto& d = vh->data();
      _vel[vh.idx()] = d.vel;
      d.vel = vh->fixed ? Vec() : _dt*d.force;
    }
    constraints.apply(tissue, _dt);
    double sum = 0.0;
    int n = 0;
    for (VH vh : tissue.vertices())
    {
      auto& d = vh->data();
      d.force = (1.0/_dt)*d.vel;
      d.vel = _vel[vh.idx()];
      sum += d.force.len2();
      n += !vh->fixed;
    }
    return judge(sum, n);
  }

  bool Relaxer::done(Tissue& tissue)
  {
    double sum = 0.0;
    for (FH fh : tissue.faces())
      sum += fh->data().force.len2();
    return judge(sum, tissue.num_faces());
  }

  void Relaxer::step(Tissue& tissue, Constraints& constraints, double max_move)
  {
    _mass.assign(_vel.size(), 1.0);
    for (EH eh : tissue.edges())
    {
      HE he = eh->he();
      const double more = std::max(0.0, eh->data().tension)/(_stiffness*std::max(1e-12, he->data().len));
      _mass[he->from().idx()] += more;
      _mass[he->to().idx()] += more;
    }
    kick(tissue.vertices(), max_move);

    constraints.apply(tissue, _dt);
    double fastest2 = 0.0;
    for (VH vh : tissue.vertices())
    {
      fastest2 = std::max(fastest2, vh->data().vel.len2());
      vh->r = tissue.box().wrap(vh->r + _dt*vh->data().vel);
    }
    constraints.moved(std::sqrt(fastest2)*_dt);
    _count++;
  }

  void Relaxer::step(Tissue& tissue, CentreModel& centres, double max_move)
  {
    int most_id = 0;
    for (FH fh : tissue.faces())
      most_id = std::max(most_id, fh.idx());
    _mass.assign(most_id + 1, 1.0);
    kick(tissue.faces(), max_move);
    if (centres.move(_dt))
      _count++;
    else
      _count = most;
  }

  template<typename Range>
  void Relaxer::kick(Range all, double max_move)
  {
    // The second half of the last kick. There is one evaluation of the forces for each move, as in AJM.
    double power = 0.0, f2 = 0.0, v2 = 0.0;
    for (auto one : all)
    {
      auto& d = one->data();
      const double m = _mass[one.idx()];
      if (_count > 0)
        d.vel += (0.5*_dt/m)*d.force;
      power += dot(d.vel, d.force);
      f2 += d.force.len2()/m;
      v2 += m*d.vel.len2();
    }
    const bool uphill = _count > 0 && !(power > 0.0);
    const double turn = f2 > 0.0 ? _alpha*std::sqrt(v2/f2) : 0.0;
    if (uphill)
    {
      _dt = std::max(slower*_dt, 0.02*_most_dt);          // a T1 makes the force jump, which must not stop everything
      _alpha = alpha_start;
      _uphill_ago = 0;
    }
    double fastest2 = 0.0;
    for (auto one : all)
    {
      auto& d = one->data();
      const double m = _mass[one.idx()];
      d.vel = uphill ? Vec() : (1.0 - _alpha)*d.vel + (turn/m)*d.force;
    }
    if (!uphill && ++_uphill_ago > wait)
    {
      _dt = std::min(faster*_dt, _most_dt);
      _alpha *= alpha_shrink;
    }
    for (auto one : all)
    {
      auto& d = one->data();
      d.vel += (0.5*_dt/_mass[one.idx()])*d.force;
      fastest2 = std::max(fastest2, d.vel.len2());
    }
    const double slow = std::min(1.0, max_move/std::max(1e-300, std::sqrt(fastest2)*_dt));
    if (slow < 1.0)
      for (auto one : all)
        one->data().vel *= slow;
  }

}
