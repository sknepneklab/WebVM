#include "force.hpp"

#include <cmath>

namespace webvm
{

  void Force::set(const std::string& name, int type, double value)
  {
    auto it = _params.find(name);
    if (it == _params.end())
      throw std::invalid_argument("Unknown force parameter: " + name);
    if (type < 0 || !std::isfinite(value))
      throw std::invalid_argument("Bad value for force parameter: " + name);
    it->second->set(type, value);
  }

  double Force::get(const std::string& name, int type) const
  {
    auto it = _params.find(name);
    if (it == _params.end() || type < 0)
      throw std::invalid_argument("Unknown force parameter: " + name);
    return (*it->second)[type];
  }

}
