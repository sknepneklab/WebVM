// The shape of cells: from Minkowski tensors to p-atic order.
//
// Follows Happel, Oberschelp et al., "Quantifying the shape of cells, from
// Minkowski tensors to p-atic orders", eLife 14, RP105680 (2025), below "the
// paper". The normals n of the outline of a cell, weighted by length, make up
// the Minkowski tensors W_1^(0,p). Their irreducible part is one complex number
// for each p (Eq. 6),
//
//   psi_p = integral over the outline of exp(i p theta_n) / 2 pi,
//
// where theta_n is the angle of the outward normal. From it follow (Eq. 7)
//
//   q_p = |psi_p|/psi_0                 how strong the order is, from 0 to 1;
//   theta_p = (arg psi_p + pi)/p        one of the p directions it points in.
//
// q_p is one for a regular polygon with p sides, and theta_p then points to one
// of its corners. For p = 2 it lies along the longer direction of the cell.

#pragma once

#include <array>
#include <complex>
#include <vector>

#include "bins.hpp"
#include "tissue.hpp"

namespace webvm
{

  //! One complex number q_p exp(i p theta_p) for each p from 2 to 6.
  struct PAtic
  {
    static constexpr int first = 2, count = 5;

    std::array<std::complex<double>, count> value{};

    std::complex<double>& operator[](int p) { return value[p - first]; }
    const std::complex<double>& operator[](int p) const { return value[p - first]; }
    double strength(int p) const { return std::abs((*this)[p]); }                      //!< q_p
    double angle(int p) const { return std::arg((*this)[p])/p; }                       //!< theta_p, between -pi/p and pi/p

    PAtic& operator+=(const PAtic& other)
    {
      for (int k = 0; k < count; k++)
        value[k] += other.value[k];
      return *this;
    }
    PAtic& operator*=(double c)
    {
      for (auto& v : value)
        v *= c;
      return *this;
    }
  };

  //! Add up the sides of a polygon, going round counter-clockwise.
  class Outline
  {
    public:

      void add(const Vec& side);
      PAtic order() const;

    private:

      PAtic _sum;
      double _length = 0.0;
  };

  PAtic shape_order(Tissue& tissue, FH cell);

  //! The order of all cells at one moment, and its averages over circles.
  /*! The average Q_p(x) is the mean of q_p exp(i p theta_p) over the cells whose centres lie within a distance R
   *  from x (Eq. 11). Neighbours that point in different directions cancel. Radii are in units of the cell radius,
   *  that of a circle with the mean area of the cells. They are at most half the width of the tissue. */
  class OrderField
  {
    public:

      explicit OrderField(Tissue& tissue);

      double cell_radius() const { return _cell_radius; }

      //! Q_p at each of these points; zero if no cell is within the radius.
      std::vector<PAtic> averages(const std::vector<Vec>& points, double radius) const;

      struct Mean
      {
        double radius;
        std::array<double, PAtic::count> strength;     //!< Mean of |Q_p| over the tissue
      };

      //! How the averages get weaker as the circle grows: R = 2, 3, 4, ... up to half the width of the tissue.
      /*! As in the paper, the mean is over the nodes of a square grid with a spacing close to the cell radius. In large
       *  tissues the grid is coarser, so that it has at most about most_nodes nodes. */
      std::vector<Mean> decay(int most_nodes = 1000) const;

    private:

      double limited(double radius) const;             //!< In units of length, and not more than half the width

      Tissue& _tissue;
      std::vector<Bins<PAtic>::Point> _cells;
      Vec _low, _high;                                 //!< The box, or the smallest rectangle around the tissue
      double _cell_radius = 1.0;
  };

}
