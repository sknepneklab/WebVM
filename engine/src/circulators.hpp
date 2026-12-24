// Range-for support: walk around a face, around a vertex, or over all live elements.
//
// The two circulators are AJM's (Rastko Sknepnek).

#pragma once

#include "types.hpp"

namespace webvm
{

  //! Half-edges around a face, counter-clockwise.
  template<typename Property>
  class FaceCirculator
  {
    public:

      class iterator
      {
        public:
          iterator(HEHandle<Property> start) : _start{start}, _cur{start} { }
          HEHandle<Property> operator*() const { return _cur; }
          iterator& operator++()
          {
            _cur = _cur->next();
            _done = (_cur == _start);
            return *this;
          }
          bool operator!=(const iterator&) const { return !_done; }
        private:
          HEHandle<Property> _start, _cur;
          bool _done = false;
      };

      explicit FaceCirculator(FaceHandle<Property> fh) : _he{fh->he()} { }
      iterator begin() const { return iterator(_he); }
      iterator end() const { return iterator(_he); }

    private:

      HEHandle<Property> _he;
  };

  //! Outgoing half-edges around a vertex.
  template<typename Property>
  class VertexCirculator
  {
    public:

      class iterator
      {
        public:
          iterator(HEHandle<Property> start) : _start{start}, _cur{start} { }
          HEHandle<Property> operator*() const { return _cur; }
          iterator& operator++()
          {
            _cur = _cur->pair()->next();
            _done = (_cur == _start);
            return *this;
          }
          bool operator!=(const iterator&) const { return !_done; }
        private:
          HEHandle<Property> _start, _cur;
          bool _done = false;
      };

      explicit VertexCirculator(VertexHandle<Property> vh) : _he{vh->he()} { }
      iterator begin() const { return iterator(_he); }
      iterator end() const { return iterator(_he); }

    private:

      HEHandle<Property> _he;
  };

  //! All elements of an array that are not erased. Elements added during the loop are not visited.
  template<typename T>
  class LiveRange
  {
    public:

      class iterator
      {
        public:
          iterator(std::vector<T>* pool, int idx, int end) : _pool{pool}, _idx{idx}, _end{end} { skip(); }
          Handle<T> operator*() const { return Handle<T>(_pool, _idx); }
          iterator& operator++() { ++_idx; skip(); return *this; }
          bool operator!=(const iterator& it) const { return _idx != it._idx; }
        private:
          void skip() { while (_idx < _end && (*_pool)[_idx].erased) ++_idx; }
          std::vector<T>* _pool;
          int _idx, _end;
      };

      explicit LiveRange(std::vector<T>& pool) : _pool{&pool}, _end{static_cast<int>(pool.size())} { }
      iterator begin() const { return iterator(_pool, 0, _end); }
      iterator end() const { return iterator(_pool, _end, _end); }

    private:

      std::vector<T>* _pool;
      int _end;
  };

}
