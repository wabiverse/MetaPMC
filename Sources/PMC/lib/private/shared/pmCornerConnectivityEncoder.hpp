/*
 * Copyright (c) 2025, Alliance for Open Media. All rights reserved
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

#include <lib/private/shared/pmIndicesArithmeticEncoder.hpp>
#include <lib/private/shared/pmReorderingInfo.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/geometry/pmGeometryReorderingInfo.hpp>
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmCornerTable.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class CornerConnectivityEncoder {
public:
  explicit CornerConnectivityEncoder(
    const std::vector<int32_t>& indices, const int32_t valuesCount)
    : _indices(indices), _valuesCount(valuesCount)
  {}
  virtual ~CornerConnectivityEncoder() = default;

  virtual Error init(const GeometryContext& geomCtx)
  {
    _indexCounter = 0;
    _prevIndexDelta = 0;
    _uniqueVertexPerEntry = false;
    return Error::OK;
  }

  Error encode(
    const GeometryContext& geomCtx,
    const bool useDedupCt,
    const GeometryReorderingInfo& geomReordering,
    ReorderingInfo& reordering,
    IndicesArithmeticEncoder& enc);

  virtual Error encodeWithGeomIndices(
    const GeometryContext& geomCtx,
    const bool useDedupCt,
    const GeometryReorderingInfo& geomReordering,
    ReorderingInfo& reordering,
    IndicesArithmeticEncoder& enc) = 0;

  void setLog(LogStream& log) { _log.rdbuf(log.rdbuf()); }

protected:

  inline void processEntry(
    const int32_t v0,
    std::vector<int32_t>& map,
    std::vector<int32_t>& imap,
    IndicesArithmeticEncoder& enc);

  void processRemainingEntries(
    std::vector<int32_t>& map, std::vector<int32_t>& imap);

  Error encodeImplicitIndices(
      const GeometryReorderingInfo& geomReordering,
      ReorderingInfo& reordering);

protected:
  const std::vector<int32_t>& _indices;
  int32_t _valuesCount {0};
  int32_t _indexCounter {0};
  int32_t _prevIndexDelta {0};
  bool _uniqueVertexPerEntry {false};

  LogStream _log {nullptr};
};

class CornerConnectivityCornerBasedEncoder
  : public CornerConnectivityEncoder {
public:
  // When `useTraversal` is set to true, the connectivity encoder will
  // traverse the connectivity to process corners belonging to the same
  // connected component first. Otherwise, the corners are processed in
  // their natural order.
  explicit CornerConnectivityCornerBasedEncoder(
    const std::vector<int32_t>& indices, const int32_t valuesCount, bool useTraversal)
    : CornerConnectivityEncoder(indices, valuesCount),
      _useTraversal(useTraversal)
  {}
  ~CornerConnectivityCornerBasedEncoder() = default;

  Error encodeWithGeomIndices(
    const GeometryContext& geomCtx,
    const bool useDedupCt,
    const GeometryReorderingInfo& geomReordering,
    ReorderingInfo& reordering,
    IndicesArithmeticEncoder& enc) override final;

private:
  inline int32_t processLeftAdjacentCorners(
    const int32_t c0,
    const int32_t v0,
    const std::vector<int32_t>& map,
    IndicesArithmeticEncoder& enc);

  inline void processRightAdjacentCorners(
    const int32_t c0,
    const int32_t v0,
    const std::vector<int32_t>& map,
    int32_t visitedCornersCount,
    IndicesArithmeticEncoder& enc);

private:
  std::vector<bool> _cornerStates;
  const CornerTable* _geomCornerTable;

  bool _useTraversal;
  std::vector<int32_t> _cornerStack;
};

}  // namespace pmc
