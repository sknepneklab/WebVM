// The flow of the tissue: velocities averaged over time and over neighbouring cells.
//
// Cells jiggle much faster than the tissue flows. Two averages bring the flow out.
// In time, every cell keeps a running mean of its velocity whose weights fall
// off as exp(-t/memory). In space, the velocity at a point is the mean over the
// cells around it with Gaussian weights. The gradient of that smooth field is
// exact, so its divergence and rotation need no finite differences.
//
// If the periodic box is sheared, all averages are over velocities relative to
// the shear. The shear itself is known, and a cell that leaves the box at the
// top comes back at the bottom with another velocity.

#pragma once

#include <vector>

#include "tissue.hpp"

namespace webvm
{

  class Flow
  {
    public:

      double memory = 5.0;           //!< Time over which velocities are averaged

      //! Start again from the present positions.
      void start(Tissue& tissue);

      //! Tell that a step was made. Every few steps the velocities are brought up to date.
      void step(Tissue& tissue, double dt);

      //! Call after a change made by hand, which can move the centres of cells without any motion.
      void skip(Tissue& tissue);

      //! Averaged velocity of a cell, relative to the shear of the box.
      Vec velocity(FH fh) const { return _weight > 0.0 ? (1.0/_weight)*fh->data().flow : Vec(); }

      //! Rate at which the box was sheared, with the same average over time.
      double shear_rate() const { return _weight > 0.0 ? _shear/_weight : 0.0; }

    private:

      void remember(Tissue& tissue);

      std::vector<Vec> _before;      //!< Centres at the last measurement, by face id
      double _strain_before = 0.0;   //!< Strain of the box at that time
      double _since = 0.0;
      double _shear = 0.0;
      double _weight = 0.0;          //!< Sum of the weights so far; close to one after a few memory times
      int _count = 0;
  };

  //! How far the centre of a cell has moved relative to the shear of the box.
  inline Vec displacement(const Box& box, const Vec& before, double strain_before, const Vec& now)
  {
    Vec d = box.min_image(now - before);
    d.x -= (box.strain() - strain_before)*(before.y + 0.5*d.y);
    return d;
  }

  //! The smooth velocity field at one moment, relative to the shear of the box.
  class FlowField
  {
    public:

      struct Sample
      {
        Vec v;
        double divergence = 0.0, rotation = 0.0;       //!< dvx/dx + dvy/dy and dvy/dx - dvx/dy
        bool inside = false;                           //!< False outside the tissue and in large wounds
      };

      //! The width is the standard deviation of the Gaussian.
      FlowField(Tissue& tissue, const Flow& flow, double width);

      Sample at(const Vec& r) const;

    private:

      struct Entry
      {
        Vec r, v;
        double area;
      };

      const Box _box;
      const double _width, _reach;
      int _nx = 1, _ny = 1;
      Vec _corner;
      double _dx = 1.0, _dy = 1.0;
      std::vector<std::vector<Entry>> _bins;
  };

}
