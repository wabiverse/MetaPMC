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

#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmMutableApproximatePriorityQueue.hpp>

namespace pmc {

class AttributeBaseTraverser {
public:
  explicit AttributeBaseTraverser() = default;
  virtual ~AttributeBaseTraverser() = default;

  virtual TraversalStrategy strategy() const = 0;

  Error init(const int32_t vectorCount, const int32_t componentsPerVector)
  {
    _vectorCount = vectorCount;
    _componentsPerVector = componentsPerVector;
    _priorities.assign(vectorCount, Priority());
    _pqueue.init();
    _pqueue.reserve(64);
    return Error::OK;
  }

  int32_t priority(const int32_t attrIndex) const
  {
    return _priorities[attrIndex].key;
  }

  bool isPriorityQueueEmpty() const { return _pqueue.empty(); }

  int32_t nextPivot()
  {
    return int32_t(_pqueue.extract() - _priorities.data());
  }

  void insertAttributeInPriorityQueue(const int32_t attrIndex)
  {
    _pqueue.insert(_priorities[attrIndex]);
  }

  virtual void updateAttributeInPriorityQueue(const int32_t attrIndex)
  {
    _pqueue.update(_priorities[attrIndex]);
  }

  virtual void updatePriorities(
    const int32_t a0,
    const int32_t a1,
    const int32_t vp,
    const int32_t v0,
    const int32_t v1,
    const std::vector<GVec>& positions) = 0;

protected:
  int32_t _componentsPerVector {0};
  int32_t _vectorCount {0};
  std::vector<Priority> _priorities;
  MutableApproximatePriorityQueue<Priority, 64> _pqueue;
};

class AttributeConnectivityGuidedTraverser : public AttributeBaseTraverser {
public:
  explicit AttributeConnectivityGuidedTraverser() : AttributeBaseTraverser() {}
  virtual ~AttributeConnectivityGuidedTraverser() = default;

  TraversalStrategy strategy() const override {
    return TraversalStrategy::CONNECTIVITY_GUIDED;
  }

  void updatePriorities(
    const int32_t a0,
    const int32_t a1,
    const int32_t,
    const int32_t,
    const int32_t,
    const std::vector<GVec>&) override
  {
    _priorities[a0].key += 8;
    _priorities[a1].key += 8;
  }
};

class AttributeGeometryGuidedTraverser : public AttributeBaseTraverser {
public:
  explicit AttributeGeometryGuidedTraverser() : AttributeBaseTraverser() {}
  virtual ~AttributeGeometryGuidedTraverser() = default;

  TraversalStrategy strategy() const override {
    return TraversalStrategy::GEOMETRY_GUIDED;
  }

  void updatePriorities(
    const int32_t a0,
    const int32_t a1,
    const int32_t vp,
    const int32_t v0,
    const int32_t v1,
    const std::vector<GVec>& positions) override final
  {
    const auto u10 = positions[v1] - positions[v0];
    const auto up0 = positions[vp] - positions[v0];
    const auto up1 = positions[vp] - positions[v1];
    _priorities[a0].key += computeApproximateDiamondAngle(u10, up0);
    _priorities[a1].key += computeApproximateDiamondAngle(-u10, up1);
  }
};

}  // namespace pmc
