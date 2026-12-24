// When and where the connectivity changes.
//
// Mesh knows how to flip, dissolve, remove and merge. This class decides.
// It takes over from AJM's topology (Rastko Sknepnek), with one kind of T1
// only: the direct flip. AJM's route through a fourfold vertex, which is
// collapsed first and split later, is not used.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "tissue.hpp"

namespace webvm
{

  class Topology
  {
    public:

      //! Number of events since the tissue was made.
      struct Events
      {
        int t1 = 0;                  //!< Edge flips
        int t1_undone = 0;           //!< Flips that only took back the previous flip of the same junction
        int wounds_made = 0;
        int wounds_closed = 0;
        int cells_ablated = 0;
        int cells_fused = 0;
        int cells_extruded = 0;
      };

      explicit Topology(Tissue& tissue) : _tissue{tissue} { }

      bool t1_enabled = true;        //!< Flip junctions shorter than min_length
      bool extrude_cells = false;    //!< Also remove triangular cells that have shrunk to almost nothing
      double min_length = 0.02;      //!< A junction shorter than this flips
      double new_length = 0.03;      //!< Its length right after the flip

      //! Apply the rules once. Call it after the vertices have moved. Returns true if anything changed.
      bool step();

      //! Destroy the two cells on either side of a junction. What is left is a wound.
      bool ablate_junction(int edge, std::string& reason);

      //! Destroy cells. Cells next to each other, or next to a wound, end up in one wound.
      bool ablate_cells(const std::vector<int>& faces, std::string& reason);

      //! Remove a junction and let the two cells become one.
      bool fuse_cells(int edge, std::string& reason);

      //! True if a wound is so narrow that it closes regardless of the length of its sides.
      bool is_narrow(FH wound) const;

      const Events& events() const { return _events; }

      //! Flips that led to new contacts between cells.
      /*! While four cells almost meet in a point, the junction between them can
       *  flip back and forth many times. AJM counts every one of these flips.
       */
      int lasting_flips() const { return _events.t1 - 2*_events.t1_undone; }
      void reset() { _events = Events(); _version++; }

      //! Goes up whenever the connectivity changes.
      std::uint32_t version() const { return _version; }

    private:

      bool flip_short_edges();
      T1Result flip(EH eh);
      bool close_wound(FH wound);
      bool make_wound(const std::vector<FH>& cells, std::string& reason);

      Tissue& _tissue;
      Events _events;
      std::uint32_t _version = 0;
  };

}
