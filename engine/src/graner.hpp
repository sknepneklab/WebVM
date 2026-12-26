// How a tissue changes shape: by stretching its cells or by rearranging them.
//
// The statistics of F. Graner, B. Dollet, C. Raufaste and P. Marmottant,
// Eur. Phys. J. E 25, 349 (2008), as in AJMAnalysis (Rastko Sknepnek).
// Everything is built from the links l between the centres of cells that share
// a junction:
//
//    texture           M = <l l>
//    strain            U = (log M - log M0)/2, where M0 is that of a regular honeycomb
//    links that stay   C = <l dl>/dt, with l half-way through the change
//    links that change T = (sum of l l over new links - the same over lost links)/dt
//    total rate        V = (M^-1 C + C^T M^-1)/2
//    rearrangements    P = -(M^-1 T + T M^-1)/4
//
// Averages are over links, and C and T are divided by the mean number of links
// before and after. Approximately V = dU/dt + P: the tissue changes shape
// because its cells do, or because they change neighbours. For a group of
// cells that turns or deforms a lot the two sides can differ by 10 to 20 per cent.
//
// Two states of the tissue a short interval apart are compared. A flip that is
// taken back in between does not count. The interval must not be long: links
// that change within it no longer contribute to V, which then comes out too
// small. Rates are therefore averaged over time separately, with weights that
// fall off as exp(-t/memory). A mean over several cells is taken over their
// links before anything is derived from it.

#pragma once

#include <cstdint>
#include <vector>

#include "tissue.hpp"

namespace webvm
{

  //! Sums over the links of one or more cells, for one interval or, with weights, for several.
  struct LinkSums
  {
    SymTensor before, after;                      //!< Sum of l l
    double n_before = 0.0, n_after = 0.0;         //!< Number of links
    double cxx = 0.0, cxy = 0.0, cyx = 0.0, cyy = 0.0;       //!< Sum of l dl/dt over the links that stay
    SymTensor changed;                            //!< Sum of l l/dt over new links minus lost links

    LinkSums& operator+=(const LinkSums& s);
    LinkSums& operator*=(double c);
    double links() const { return 0.5*(n_before + n_after); }
    SymTensor strain(double cell_area) const;     //!< U at the end; cell_area sets M0
    SymTensor total_rate() const;                 //!< V
    double rotation_rate() const;                 //!< Angular velocity, positive if counter-clockwise
    SymTensor rearrangement_rate() const;           //!< P
  };

  class Graner
  {
    public:

      double interval = 1.0;         //!< Time between the two states that are compared
      double strain = 0.02;          //!< If the box has been sheared by this much, they are compared earlier
      double memory = 5.0;           //!< Time over which the rates of single cells are averaged; 0 for the last interval only

      //! What has happened to a group of cells since the start.
      struct History
      {
        SymTensor total;             //!< Integral of V
        SymTensor rearranged;        //!< Integral of P
        SymTensor strain;            //!< U now less U at the start
        SymTensor first;             //!< U at the start
        bool begun = false;
      };

      //! Forget everything and begin with the present state. The area sets the unstrained texture.
      void start(Tissue& tissue, double cell_area);

      //! Tell that a step was made. Once an interval is over, the rates are worked out.
      void step(Tissue& tissue, double dt);

      //! Call after a change made by hand. The present interval starts again.
      void skip(Tissue& tissue);

      //! Compare the tissue with the state at the start of the interval now.
      void compare(Tissue& tissue);

      //! Links of a cell, averaged over the completed intervals. Null if there are none.
      const LinkSums* sums(FH fh) const;
      bool ready() const { return _ready; }                  //!< False until the first interval is over

      //! Links of a cell as they are now, in the fields for the end.
      static LinkSums links(Tissue& tissue, FH fh);

      const History& all() const { return _all; }
      const History& active() const { return _active; }      //!< Cells of a type other than 0
      double cell_area() const { return _cell_area; }

      //! True if all neighbours of a cell are cells. Others have links on one side only, which looks like strain.
      static bool surrounded(Tissue& tissue, FH fh);

    private:

      struct Link
      {
        std::uint32_t to;                         //!< Uid of the other cell
        Vec l;
      };

      struct State
      {
        std::vector<std::uint32_t> uid;           //!< By face id; 0 if there was no cell
        std::vector<int> start;                   //!< First link of the cell; the next entry is the end
        std::vector<Link> link;
      };

      static void record(Tissue& tissue, State& state);
      void add(History& history, const LinkSums& sums, double dt) const;

      State _before;
      std::vector<LinkSums> _sums;                //!< By face id
      std::vector<std::uint32_t> _sums_uid;
      double _since = 0.0, _strain_before = 0.0, _cell_area = 1.0;
      bool _ready = false;
      History _all, _active;
  };

}
