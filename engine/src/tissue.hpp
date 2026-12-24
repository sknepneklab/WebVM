// The mesh type used everywhere outside mesh.hpp.

#pragma once

#include "mesh.hpp"
#include "property.hpp"

namespace webvm
{
  using Tissue = Mesh<Property>;
  using HE = Tissue::HE;
  using VH = Tissue::VH;
  using EH = Tissue::EH;
  using FH = Tissue::FH;
}
