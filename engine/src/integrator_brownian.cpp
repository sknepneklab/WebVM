#include "integrator_brownian.hpp"

#include <cmath>

namespace webvm
{

  std::string IntegratorBrownian::step(Tissue& tissue, Constraints& constraints, RNG& rng, double max_move)
  {
    const double mu = 1.0/friction;
    const double noise = std::sqrt(2.0*temperature*mu/dt);
    for (VH vh : tissue.vertices())
    {
      Vec v;
      if (!vh->fixed)
      {
        v = mu*vh->data().force;
        if (temperature > 0.0)
        {
          const double nx = rng.gauss_rng(), ny = rng.gauss_rng();
          v += noise*Vec(nx, ny);
        }
      }
      vh->data().vel = v;
    }
    constraints.apply(tissue, dt);

    double fastest2 = 0.0;
    for (VH vh : tissue.vertices())
    {
      const double v2 = vh->data().vel.len2();
      if (!std::isfinite(v2))
        return "The force on a vertex is not a finite number.";
      if (v2 > fastest2)
        fastest2 = v2;
    }
    if (std::sqrt(fastest2)*dt > max_move)
      return "The time step is too large: a vertex would move too far in one step.";

    for (VH vh : tissue.vertices())
      vh->r = tissue.box().wrap(vh->r + dt*vh->data().vel);
    constraints.moved(std::sqrt(fastest2)*dt);
    return "";
  }

}
