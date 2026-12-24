#include <stdexcept>

#include "check.hpp"
#include "simulation.hpp"

using namespace webvm;

TEST("periodic tissues have the requested size, V = 2N and E = 3N")
{
  for (int n : {25, 50, 400, 1500})
    for (std::uint32_t seed = 1; seed <= 5; seed++)
    {
      Simulation sim;
      TissueSpec spec;
      spec.cells = n;
      spec.cell_area = 2.5;
      sim.create_periodic(spec, seed);
      CHECK_VALID(sim);
      CHECK(sim.num_cells() == n);
      CHECK(sim.tissue().num_vertices() == 2*n);
      CHECK(sim.tissue().num_edges() == 3*n);
      CHECK_CLOSE(sim.mean_area(), 2.5, 1e-9);
      CHECK_CLOSE(sim.tissue().box().area(), 2.5*n, 1e-6);
      CHECK(sim.num_folded() == 0);
    }
}

TEST("open tissues have the requested size and one outline")
{
  for (int n : {7, 37, 300, 1500})
    for (Lattice lattice : {Lattice::Random, Lattice::Hexagonal})
      for (Shape shape : {Shape::Disc, Shape::Rectangle})
        for (std::uint32_t seed = 1; seed <= 5; seed++)
        {
          Simulation sim;
          TissueSpec spec;
          spec.cells = n;
          spec.cell_area = 0.7;
          spec.lattice = lattice;
          spec.shape = shape;
          spec.aspect = 1.5;
          sim.create_open(spec, seed);
          CHECK_VALID(sim);
          CHECK(sim.num_cells() == n);
          CHECK(sim.tissue().num_faces() == n + 1);
          CHECK_CLOSE(sim.mean_area(), 0.7, 1e-9);
          CHECK(sim.num_folded() == 0);
        }
}

TEST("a hexagonal tissue is made of regular hexagons")
{
  Simulation sim;
  TissueSpec spec;
  spec.cells = 100;
  spec.lattice = Lattice::Hexagonal;
  sim.create_periodic(spec, 1);
  for (FH fh : sim.tissue().faces())
  {
    CHECK(fh->nsides == 6);
    CHECK_CLOSE(fh->data().area, 1.0, 1e-9);
    CHECK_CLOSE(fh->data().perim, std::sqrt(8.0*std::sqrt(3.0)), 1e-9);
  }
}

TEST("disordered tissues with few relaxation steps are still valid")
{
  for (int relax : {0, 1, 2})
    for (std::uint32_t seed = 1; seed <= 20; seed++)
    {
      Simulation sim;
      TissueSpec spec;
      spec.cells = 200;
      spec.relax = relax;
      sim.create_periodic(spec, seed);
      CHECK_VALID(sim);
      sim.create_open(spec, seed);
      CHECK_VALID(sim);
    }
}

TEST("the same seed gives the same tissue, another seed a different one")
{
  Simulation a, b, c;
  TissueSpec spec;
  a.create_periodic(spec, 7);
  b.create_periodic(spec, 7);
  c.create_periodic(spec, 8);
  CHECK(a.tissue().vertex(10)->r.x == b.tissue().vertex(10)->r.x);
  CHECK(a.tissue().vertex(10)->r.x != c.tissue().vertex(10)->r.x);
}

TEST("wrong input is refused")
{
  Simulation sim;
  TissueSpec spec;
  spec.cells = 3;
  int thrown = 0;
  try { sim.create_periodic(spec, 1); } catch (const std::invalid_argument&) { thrown++; }
  // Two cells on the same side of a junction (the second polygon is clockwise).
  try { sim.create({{0, 0}, {1, 0}, {1, 1}, {0, 1}, {2, 0}, {2, 1}}, {{0, 1, 2, 3}, {1, 2, 5, 4}}, Box(), 1); }
  catch (const std::invalid_argument&) { thrown++; }
  // Two separate cells.
  try { sim.create({{0, 0}, {1, 0}, {0, 1}, {5, 0}, {6, 0}, {5, 1}}, {{0, 1, 2}, {3, 4, 5}}, Box(), 1); }
  catch (const std::invalid_argument&) { thrown++; }
  spec.cells = 60;
  spec.aspect = 4.0;
  try { sim.create_periodic(spec, 1); } catch (const std::invalid_argument&) { thrown++; }
  CHECK(thrown == 4);
}
