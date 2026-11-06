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

#include <lib/private/pmMath.hpp>
#include <lib/private/xtd/bit.hpp>

#include <cassert>
#include <cstdint>
#include <vector>

namespace pmc {

class ActiveList {
  static constexpr int32_t BucketSizeLog2 = 6;
  static constexpr int32_t BucketSize = 64;
  static constexpr int32_t BucketSizeMinus1 = 63;

public:
  ActiveList() = default;
  ActiveList(const ActiveList&) = default;
  ActiveList& operator=(const ActiveList&) = default;
  ~ActiveList() = default;

  void init(const int32_t sz)
  {
    assert(sz > 0);
    _size = sz;
    _states.assign((_size + BucketSizeMinus1) >> BucketSizeLog2, uint64_t(0));
  }

  int32_t size() const { return _size; }

  int32_t bucketIndex(const int32_t index) const
  {
    assert(index >= 0 && index < _size);
    return index >> BucketSizeLog2;
  }

  int32_t bucketStartIndex(const int32_t bindex) const
  {
    assert(bindex >= 0 && bindex < int32_t(_states.size()));
    return bindex << BucketSizeLog2;
  }

  int32_t indexInBucket(const int32_t index) const
  {
    assert(index >= 0 && index < _size);
    return index & BucketSizeMinus1;
  }

  bool state(const int32_t index) const
  {
    return (_states[bucketIndex(index)] >> indexInBucket(index)) & 1;
  }

  void add(const int32_t index)
  {
    _states[bucketIndex(index)] |= uint64_t(1) << indexInBucket(index);
  }

  void remove(const int32_t index)
  {
    assert(state(index));
    _states[bucketIndex(index)] &= ~(uint64_t(1) << indexInBucket(index));
  }

  int32_t nextActive(const int32_t index) const
  {
    if (state(index)) {
      return index;
    }
    const auto eindex0 = indexInBucket(index);
    auto bindex = bucketIndex(index);
    auto eindex = xtd::countr_zero(_states[bindex] >> eindex0);
    if (eindex < 64) {
      eindex += eindex0;
    } else {
      const auto maxBucketIndexMinus1 = int32_t(_states.size()) - 1;
      while (eindex == 64 && bindex < maxBucketIndexMinus1) {
        eindex = xtd::countr_zero(_states[++bindex]);
      }
    }
    return std::min(_size - 1, bucketStartIndex(bindex) + eindex);
  }

  int32_t prevActive(const int32_t index) const
  {
    if (state(index)) {
      return index;
    }
    const auto eindex0 = indexInBucket(index);
    const auto shift0 = BucketSizeMinus1 - eindex0;
    auto bindex = bucketIndex(index);
    auto eindex = 63 - xtd::countl_zero(_states[bindex] << shift0);
    if (eindex != -1) {
      eindex -= shift0;
    } else {
      while (eindex == -1 && bindex > 0) {
        eindex = 63 - xtd::countl_zero(_states[--bindex]);
      }
    }
    return std::max(0, bucketStartIndex(bindex) + eindex);
  }

  int32_t
  computePositiveLocalIndex(const int32_t start, const int32_t target) const
  {
    assert(start <= target);
    assert(start >= 0 && start <= _size);
    assert(target >= 0 && target < _size);
    const auto tindex = bucketIndex(target);
    auto index = bucketIndex(start);
    auto localIndex = xtd::popcount(_states[index] >> indexInBucket(start));
    while (index < tindex) {
      localIndex += xtd::popcount(_states[++index]);
    }
    localIndex -= xtd::popcount(_states[tindex] >> indexInBucket(target));
    return localIndex;
  }

  int32_t computeLocalIndex(const int32_t start, const int32_t target) const
  {
    assert(state(target));
    if (start == target) {
      return 0;
    }
    if (start <= target) {
      const auto next = nextActive(start);
      assert(state(next));
      return computePositiveLocalIndex(next, target);
    } else {
      const auto prev = prevActive(start);
      assert(state(prev));
      return -computePositiveLocalIndex(target, prev);
    }
  }

  int32_t computeGlobalIndex(
    int32_t start, int32_t localIndex, const bool direction) const
  {
    if (!state(start)) {
      start = direction ? prevActive(start) : nextActive(start);
    }

    if (localIndex == 0) {
      return start;
    }

    auto bindex = bucketIndex(start);
    auto eindex = indexInBucket(start);
    auto globalIndex = start;
    if (localIndex >= 0) {
      auto nextActiveCountInBucket = xtd::popcount(_states[bindex] >> eindex);
      auto step = BucketSize - eindex;
      while (localIndex - nextActiveCountInBucket >= 0) {
        assert(bindex + 1 < int32_t(_states.size()));
        localIndex -= nextActiveCountInBucket;
        globalIndex += step;
        nextActiveCountInBucket = xtd::popcount(_states[++bindex]);
        step = BucketSize;
      }
      auto bstates = _states[bindex] >> indexInBucket(globalIndex);
      eindex = xtd::countr_zero(bstates);
      assert(eindex >= 0 && eindex <= 63);
      globalIndex += eindex;
      bstates >>= ((eindex + 1) & 63);
      while (localIndex-- > 0) {
        eindex = xtd::countr_zero(bstates) + 1;
        assert(eindex >= 0 && eindex <= 63);
        globalIndex += eindex;
        bstates >>= eindex;
      }
    } else {
      auto prevActiveCountInBucket =
        xtd::popcount(_states[bindex] << (BucketSizeMinus1 - eindex));
      auto step = 1 + eindex;
      while (localIndex + prevActiveCountInBucket <= 0) {
        assert(bindex > 0);
        localIndex += prevActiveCountInBucket;
        globalIndex -= step;
        prevActiveCountInBucket = xtd::popcount(_states[--bindex]);
        step = BucketSize;
      }
      auto bstates = _states[bindex]
        << (BucketSizeMinus1 - indexInBucket(globalIndex));
      eindex = xtd::countl_zero(bstates);
      assert(eindex >= 0);
      globalIndex -= eindex;
      bstates <<= ((eindex + 1) & 63);
      while (localIndex++ < 0) {
        eindex = xtd::countl_zero(bstates) + 1;
        assert(eindex >= 0 && eindex <= 63);
        globalIndex -= eindex;
        bstates <<= eindex;
      }
    }
    return globalIndex;
  }

private:
  int32_t _size {0};
  std::vector<uint64_t> _states;
};

}  // namespace pmc
