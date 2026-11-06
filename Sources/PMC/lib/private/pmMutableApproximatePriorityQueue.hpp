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

#include <lib/public/pmc/pmTypesAndConstants.hpp>

#include <vector>

namespace pmc {

// T should define
// quantizedKey() decided to choose the priority bucket
// key element key
// bucketIndex returns the bucket index
// positionInBucket returns the index in the bucket or -1 if not in the queue

template<typename T, int32_t BucketCount>
class MutableApproximatePriorityQueue {
public:
  MutableApproximatePriorityQueue() = default;
  MutableApproximatePriorityQueue(const MutableApproximatePriorityQueue&) =
    default;
  MutableApproximatePriorityQueue&
  operator=(const MutableApproximatePriorityQueue&) = default;
  ~MutableApproximatePriorityQueue() = default;

  Error init()
  {
    _maxBucketSize.fill(0);
    return Error::OK;
  }

  int32_t size() const { return _count; }

  int32_t maxBucketSize(const int32_t bucketIndex) const
  {
    assert(bucketIndex >= 0 && bucketIndex < BucketCount);
    return _maxBucketSize[bucketIndex];
  }

  int32_t bucketSize(const int32_t bucketIndex) const
  {
    assert(bucketIndex >= 0 && bucketIndex < BucketCount);
    return _buckets[bucketIndex].size();
  }

  const T*
  element(const int32_t bucketIndex, const int32_t positionInBucket) const
  {
    assert(bucketIndex >= 0 && bucketIndex < BucketCount);
    assert(
      positionInBucket >= 0
      && positionInBucket < int32_t(_buckets[bucketIndex].size()));
    if (
      positionInBucket < 0
      || positionInBucket >= int32_t(_buckets[bucketIndex].size())) {
      return nullptr;
    }
    return _buckets[bucketIndex][positionInBucket];
  }

  bool empty() const { return _count == 0; }

  void reserve(const int32_t sz)
  {
    for (auto array : _buckets) {
      array.reserve(sz);
    }
  }

  void clear()
  {
    std::fill(_maxBucketSize, _maxBucketSize + BucketCount, 0);
    for (auto array : _buckets) {
      array.resize(0);
    }
  }

  T* top() const
  {
    return _highPriorityBucketIndex == -1
      ? nullptr
      : _buckets[_highPriorityBucketIndex].back();
  }

  T* remove(T& e)
  {
    const auto positionInBucket = e.positionInBucket;
    if (positionInBucket < 0) {
      return nullptr;
    }
    const auto bucketIndex = e.bucketIndex;
    assert(bucketIndex >= 0 && bucketIndex < BucketCount);
    assert(
      positionInBucket >= 0
      && positionInBucket < int32_t(_buckets[bucketIndex].size()));
    auto& bucket = _buckets[bucketIndex];
    assert(!bucket.empty());
    const int32_t lastPositionInBucket = int32_t(bucket.size()) - 1;
    if (positionInBucket != lastPositionInBucket) {
      this->swap(bucketIndex, positionInBucket, lastPositionInBucket);
    }
    return removeLastElement(bucketIndex);
  }

  T* extract()
  {
    if (_highPriorityBucketIndex < 0) {
      assert(empty());
      return nullptr;
    }
    return removeLastElement(_highPriorityBucketIndex);
  }

  void insert(T& e)
  {
    const auto bucketIndex = e.quantizedKey();
    assert(bucketIndex >= 0 && bucketIndex < BucketCount);
    _highPriorityBucketIndex = std::max(bucketIndex, _highPriorityBucketIndex);
    auto& bucket = _buckets[bucketIndex];
    const int32_t positionInBucket = int32_t(bucket.size());
    e.positionInBucket = positionInBucket;
    e.bucketIndex = bucketIndex;
    bucket.push_back(&e);
    ++_count;
    _maxBucketSize[bucketIndex] =
      std::max(_maxBucketSize[bucketIndex], int32_t(bucket.size()));
  }

  void update(T& e)
  {
    if (remove(e) != nullptr) {
      insert(e);
    }
  }

private:
  void swap(
    const int32_t indexInBucket,
    const int32_t position1,
    const int32_t position2)
  {
    assert(position1 != position2);
    assert(indexInBucket >= 0 && indexInBucket < BucketCount);
    auto& bucket = _buckets[indexInBucket];
    assert(position1 >= 0 && position1 < int32_t(bucket.size()));
    assert(position2 >= 0 && position2 < int32_t(bucket.size()));
    auto& element1 = bucket[position1];
    auto& element2 = bucket[position2];
    std::swap(element1, element2);
    element1->positionInBucket = position1;
    element2->positionInBucket = position2;
  }

  T* removeLastElement(const int32_t bucketIndex)
  {
    auto& bucket = _buckets[bucketIndex];
    assert(!bucket.empty());
    T* dead = bucket.back();
    bucket.pop_back();
    dead->positionInBucket = -1;  // not in heap
    --_count;
    if (_count == 0) {
      _highPriorityBucketIndex = -1;
    } else {
      while (_highPriorityBucketIndex >= 0
             && _buckets[_highPriorityBucketIndex].empty()) {
        --_highPriorityBucketIndex;
      }
    }
    return dead;
  }

private:
  int32_t _count {0};
  int32_t _highPriorityBucketIndex {-1};
  std::array<std::vector<T*>, BucketCount> _buckets;
  std::array<int32_t, BucketCount> _maxBucketSize;
};

}  // namespace pmc
