#include "integrator_brownian.hpp"

#include <algorithm>
#include <cmath>

namespace webvm
{

  std::string IntegratorBrownian::step(Tissue& tissue, WetFriction& wet, std::uint32_t version, JunctionDriver& driver, const Growth& growth,
                                       Constraints& constraints, RNG& rng, double max_move, double dt, double shear_rate)
  {
    if (wet.enabled)
    {
      if (temperature > 0.0)
        return "Wet friction only works without noise.";
      const std::string problem = wet.solve(tissue, friction, version, shear_rate);
      if (!problem.empty())
        return problem;
    }
    const double mu = wet.enabled ? 0.0 : 1.0/friction;
    const double noise = std::sqrt(2.0*temperature*mu/dt);
    // The limit on how far a vertex may move is there to catch a time step that is too long for the forces.
    // Random kicks are rarely but legitimately several times larger than usual, so only their usual size is checked.
    if (noise*dt > 0.25*max_move)
      return "The noise is too strong for this time step.";
    double strongest2 = 0.0;
    for (VH vh : tissue.vertices())
    {
      Vec v;
      if (!vh->fixed)
      {
        v = wet.enabled ? vh->data().vel : mu*vh->data().force;
        const double v2 = v.len2();
        if (!std::isfinite(v2))
          return "The force on a vertex is not a finite number.";
        strongest2 = std::max(strongest2, v2);
        if (temperature > 0.0)
        {
          const double nx = rng.gauss_rng(), ny = rng.gauss_rng();
          v += noise*Vec(nx, ny);
        }
      }
      vh->data().vel = v;
    }
    if (std::sqrt(strongest2)*dt > max_move)
      return "The time step is too large: a vertex would move too far in one step.";
    driver.apply(tissue);
    growth.apply(tissue, dt);
    constraints.apply(tissue, dt);

    double fastest2 = 0.0;
    for (VH vh : tissue.vertices())
      fastest2 = std::max(fastest2, vh->data().vel.len2());

    for (VH vh : tissue.vertices())
      vh->r = tissue.box().wrap(vh->r + dt*vh->data().vel);
    constraints.moved(std::sqrt(fastest2)*dt);
    return "";
  }

}
