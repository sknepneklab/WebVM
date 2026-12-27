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

  //! Why a junction may not flip, in words for the user.
  std::string explain(T1Result result);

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
        int cells_fused = 0;         //!< Times that cells were made into one
        int cells_removed = 0;       //!< Cells that have left the tissue without a wound
        int cells_divided = 0;
        int cells_added = 0;
      };

      explicit Topology(Tissue& tissue) : _tissue{tissue} { }

      bool t1_enabled = true;        //!< Flip junctions shorter than min_length
      bool extrude_cells = false;    //!< Remove triangular cells that have shrunk to almost nothing
      double min_length = 0.02;      //!< A junction shorter than this flips
      double new_length = 0.03;      //!< Its length right after the flip

      //! Apply the rules once. Call it after the vertices have moved. Returns true if anything changed.
      bool step();

      //! From now on no junction flips by itself more often than this. Zero means that there is no limit.
      /*! Four cells can be at rest only if they meet in a point. A junction between them would then flip back and forth forever. */
      void limit_flips(int most);

      //! Flip one junction now, whatever its length and even if t1_enabled is off.
      T1Result flip_junction(int edge);

      //! Give the cells of a periodic tissue the contacts of these polygons, see Mesh::rewire. Cells that are not listed leave.
      void rewire(const std::vector<FH>& cells, const std::vector<Vec>& points, const std::vector<std::vector<int>>& polygons);

      // Changes made by hand. If something is refused, reason says why. Those that take several cells
      // do what they can, and return false only if they could do nothing at all.

      //! Destroy the cells on either side of a junction. What is left is a wound.
      bool ablate_junction(int edge, std::string& reason);

      //! Destroy cells. Cells next to each other, or next to a wound, end up in one wound.
      /*! At the edge of the tissue there is no wound: the outline moves in. */
      bool ablate_cells(const std::vector<int>& faces, std::string& reason);

      //! Let cells shrink until they are gone. Cells at the edge of the tissue come off at once.
      bool remove_cells(const std::vector<int>& faces, std::string& reason);

      //! Remove the junctions between cells that form one patch, so that they become one cell.
      bool fuse_cells(const std::vector<int>& faces, std::string& reason);

      //! Split a cell in two. Returns the new cell, or an invalid handle.
      /*! As in AJM, the new junction runs through the centre, across the long
       *  axis. If a point and a direction are given, it follows that line.
       *  Preferred areas are divided like the area itself. The caller has to
       *  set the preferred perimeters.
       */
      FH divide_cell(int face, const Vec* through, const Vec* direction, std::string& reason);

      //! Attach a new cell of about the given area to a junction at the edge of an open tissue.
      FH add_cell(int edge, double area, std::string& reason);

      //! True if a wound is so narrow that it closes regardless of the length of its sides.
      bool is_narrow(FH wound) const;

      const Events& events() const { return _events; }

      //! Flips that led to new contacts between cells.
      /*! While four cells almost meet in a point, the junction between them can
       *  flip back and forth many times. AJM counts every one of these flips.
       */
      int lasting_flips() const { return _events.t1 - 2*_events.t1_undone; }
      void reset() { _events = Events(); _version++; }

      //! Say that something else about the cells has changed, such as their types.
      void touch() { _version++; }

      //! Goes up whenever the connectivity changes.
      std::uint32_t version() const { return _version; }

    private:

      bool flip_short_edges();
      T1Result flip(EH eh);
      bool close(FH fh);
      bool find_cells(const std::vector<int>& faces, std::vector<FH>& cells, std::string& reason);
      std::vector<std::vector<FH>> patches(const std::vector<FH>& cells);
      bool cut_out(const std::vector<FH>& patch, std::string& reason);

      Tissue& _tissue;
      Events _events;
      std::uint32_t _version = 0;
      int _most_flips = 0;
  };

}
