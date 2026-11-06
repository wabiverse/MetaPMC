/*
 * Copyright (c) 2024, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause
 * Clear License was not distributed with this source code in the LICENSE file,
 * you can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If
 * the Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */

#pragma once

#include <lib/private/xtd/checkedwrappers.hpp>

#include <lib/public/pmc/pmTypesAndConstants.hpp>

#include <vector>

namespace pmc {

template<typename T> class Adjacency {
public:
  Adjacency() = default;
  Adjacency(const Adjacency&) = default;
  Adjacency& operator=(const Adjacency&) = default;
  ~Adjacency() = default;

  void clear()
  {
    _shifts.resize(0);
    _neighborCounts.resize(0);
    _neighbors.resize(0);
  }

  int32_t size() const { return int32_t(_neighborCounts.size()); }
  void init(const int32_t sz)
  {
    _shifts.assign(sz + 1, 0);
    _shifts.front() = 0;
    _neighborCounts.assign(sz, 0);
  }
  void incrementNeighborCount(const int32_t i)
  {
    assert(i < size());
    ++_shifts[i + 1];
  }
  void incrementNeighborCount(const int32_t i, const int32_t count)
  {
    assert(i < size());
    _shifts[i + 1] += count;
  }

  void updateShift()
  {
    for (int32_t i = 1, count = int32_t(_shifts.size()); i < count; ++i) {
      _shifts[i] += _shifts[i - 1];
    }
    if constexpr (std::is_integral<T>::value) {
      _neighbors.assign(_shifts.back(), -1);
    } else {
      _neighbors.assign(_shifts.back(), {});
    }
  }

  int32_t maxNeighborCount(const int32_t i) const
  {
    assert(i < size());
    assert(_shifts[i + 1] >= _shifts[i]);
    return _shifts[i + 1] - _shifts[i];
  }

  int32_t neighborCount(const int32_t i) const
  {
    assert(i < size());
    return _neighborCounts[i];
  }

  int32_t findNeighbor(const int32_t i, const T& neighbor) const
  {
    assert(i >= 0 && i <= size());
    for (int32_t k = _shifts[i]; k < _shifts[i + 1]; ++k) {
      if (_neighbors[k] == neighbor) {
        return k;
      }
    }
    return -1;
  }

  void insertNeighbor(const int32_t i, const T& neighbor)
  {
    assert(i >= 0 && i <= size());
    if constexpr (std::is_integral<T>::value) {
      assert(neighbor >= 0);
    }
    assert(neighbor >= 0);
    assert(_neighborCounts[i] <= maxNeighborCount(i));
    if (
      _neighborCounts[i] == maxNeighborCount(i)
      || findNeighbor(i, neighbor) >= 0) {
      return;
    }
    addNeighbor(i, neighbor);
  }

  void addNeighbor(const int32_t i, const T& neighbor)
  {
    assert(i >= 0 && i <= size());
    if constexpr (std::is_integral<T>::value) {
      assert(neighbor >= 0);
    }
    assert(_neighborCounts[i] < maxNeighborCount(i));
    _neighbors[_shifts[i] + _neighborCounts[i]++] = neighbor;
  }

  void deleteLastNeighbor(const int32_t i)
  {
    assert(i >= 0 && i <= size());
    auto& count = _neighborCounts[i];
    if (count) {
      _neighbors[_shifts[i] + (--count)] = -1;
    }
  }

  int32_t neighborsStartIndex(const int32_t i) const
  {
    assert(i < size());
    return _shifts[i];
  }

  int32_t neighborsEndIndex(const int32_t i) const
  {
    assert(i < size());
    return _shifts[i] + _neighborCounts[i];
  }

  void optimize()
  {
    const auto sz = size();
    for (int32_t v = 0, nstart = 0; v < sz; ++v) {
      const auto start = neighborsStartIndex(v);
      const auto end = neighborsEndIndex(v);
      const auto ncount = end - start;
      for (int32_t n = 0; n < ncount && start != nstart; ++n) {
        _neighbors[nstart + n] = _neighbors[start + n];
      }
      nstart += ncount;
    }
    _shifts[0] = 0;
    for (int32_t v = 0, shift = _neighborCounts[0]; v < sz; ++v) {
      _shifts[v + 1] = shift;
      if (v + 1 < sz)
        shift += _neighborCounts[v + 1];
    }
    _neighbors.resize(_shifts[sz]);
  }

  const std::vector<T>& neighbors() const { return _neighbors; }
  std::vector<T>& neighbors() { return _neighbors; }

  const std::vector<int32_t>& shifts() const { return _shifts; }
  std::vector<int32_t>& shifts() { return _shifts; }

  const std::vector<int32_t>& neighborCounts() const
  {
    return _neighborCounts;
  }
  std::vector<int32_t>& neighborCounts() { return _neighborCounts; }

private:
  std::vector<int32_t> _shifts;
  std::vector<int32_t> _neighborCounts;
  std::vector<T> _neighbors;
};

}  // namespace pmc
