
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

#include <lib/private/pmActiveList.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmMutableApproximatePriorityQueue.hpp>

namespace pmc {

class GeometryBaseTraverser {
public:
  explicit GeometryBaseTraverser() = default;
  virtual ~GeometryBaseTraverser() = default;

  Error init(const int32_t vertexCount)
  {
    _activeList.init(vertexCount);
    _priorities.assign(vertexCount, Priority());
    _pqueue.init();
    _pqueue.reserve(64);
    return Error::OK;
  }

  void addVertexToActiveList(const int32_t vertexIndex)
  {
    _activeList.add(vertexIndex);
  }

  void removeVertexFromActiveList(const int32_t vertexIndex)
  {
    _activeList.remove(vertexIndex);
  }

  bool state(const int32_t vertexIndex) const
  {
    return _activeList.state(vertexIndex);
  }

  int32_t computeLocalIndex(const int32_t start, const int32_t target) const
  {
    return _activeList.computeLocalIndex(start, target);
  }

  int32_t computeGlobalIndex(
    const int32_t start, const int32_t localIndex, const bool direction) const
  {
    return _activeList.computeGlobalIndex(start, localIndex, direction);
  }

  int32_t priority(const int32_t vertexIndex) const
  {
    return _priorities[vertexIndex].key;
  }

  int32_t setPriority(const int32_t vertexIndex, const int32_t newPriority)
  {
    return _priorities[vertexIndex].key = newPriority;
  }

  bool isPriorityQueueEmpty() const { return _pqueue.empty(); }

  int32_t nextPivot()
  {
    return int32_t(_pqueue.extract() - _priorities.data());
  }

  void insertVertexInPriorityQueue(const int32_t vertexIndex)
  {
    _pqueue.insert(_priorities[vertexIndex]);
  }

  virtual void updateVertexInPriorityQueue(const int32_t vertexIndex)
  {
    _pqueue.update(_priorities[vertexIndex]);
  }

  virtual void updatePriorities(
    const int32_t vp,
    const int32_t v0,
    const int32_t v1,
    const std::vector<Vec3<int32_t>>& positions) = 0;

protected:
  ActiveList _activeList;
  std::vector<Priority> _priorities;
  MutableApproximatePriorityQueue<Priority, 64> _pqueue;
};

class GeometryConnectivityGuidedTraverser : public GeometryBaseTraverser {
public:
  explicit GeometryConnectivityGuidedTraverser() : GeometryBaseTraverser() {}
  virtual ~GeometryConnectivityGuidedTraverser() = default;

  void updatePriorities(
    const int32_t v,
    const int32_t d,
    const int32_t,
    const std::vector<Vec3<int32_t>>&) override
  {
    _priorities[v].key += getDiamondAngle(d);
  }
};

class GeometryGeometryGuidedTraverser : public GeometryBaseTraverser {
public:
  explicit GeometryGeometryGuidedTraverser() : GeometryBaseTraverser() {}
  virtual ~GeometryGeometryGuidedTraverser() = default;

  void updatePriorities(
    const int32_t v0,
    const int32_t v1,
    const int32_t v2,
    const std::vector<Vec3<int32_t>>& positions) override final
  {
    const auto u10 = positions[v0] - positions[v1];
    const auto u12 = positions[v2] - positions[v1];
    _priorities[v1].key += computeApproximateDiamondAngle(u12, u10);
  }
};

}  // namespace pmc
