#include "force_compute.hpp"

#include "force_area.hpp"
#include "force_margin.hpp"
#include "force_nematic.hpp"
#include "force_perimeter.hpp"
#include "force_propulsion.hpp"
#include "force_repulsion.hpp"

namespace webvm
{

  void ForceCompute::add(const std::string& name)
  {
    if (_forces.count(name))
      return;
    if (name == "area")
      _forces[name] = std::make_unique<ForceArea>();
    else if (name == "perimeter")
      _forces[name] = std::make_unique<ForcePerimeter>();
    else if (name == "margin")
      _forces[name] = std::make_unique<ForceMargin>();
    else if (name == "propulsion")
      _forces[name] = std::make_unique<ForcePropulsion>();
    else if (name == "nematic")
      _forces[name] = std::make_unique<ForceNematic>();
    else if (name == "repulsion")
      _forces[name] = std::make_unique<ForceRepulsion>();
    else
      throw std::invalid_argument("Unknown force: " + name);
    _forces[name]->centres = _centres;
  }

  void ForceCompute::use_centres(bool centres)
  {
    _centres = centres;
    for (auto& f : _forces)
      f.second->centres = centres;
  }

  Force& ForceCompute::get(const std::string& name)
  {
    auto it = _forces.find(name);
    if (it == _forces.end())
      throw std::invalid_argument("This force is not switched on: " + name);
    return *it->second;
  }

  void ForceCompute::compute()
  {
    for (VH vh : _tissue.vertices())
      vh->data().force = Vec();
    for (EH eh : _tissue.edges())
      eh->data().tension = 0.0;
    if (_centres)
      for (FH fh : _tissue.faces())
        fh->data().force = Vec();
    for (auto& f : _forces)
    {
      f.second->prepare(_tissue);
      if (_centres && f.second->add_centre_forces(_tissue))
        continue;
      for (EH eh : _tissue.edges())
        f.second->add_forces(eh);
    }
  }

  void ForceCompute::compute_stress()
  {
    for (FH fh : _tissue.faces())
      fh->data().stress = SymTensor();
    for (auto& f : _forces)
    {
      f.second->prepare(_tissue);
      f.second->add_stress(_tissue);
    }
  }

  double ForceCompute::energy(FH fh)
  {
    double e = 0.0;
    for (auto& f : _forces)
      e += f.second->energy(_tissue, fh);
    return e;
  }

  double ForceCompute::energy()
  {
    double e = 0.0;
    for (FH fh : _tissue.faces())
      e += energy(fh);
    return e;
  }

  void ForceCompute::advance(double dt, RNG& rng)
  {
    for (auto& f : _forces)
      f.second->advance(_tissue, dt, rng);
  }

}
