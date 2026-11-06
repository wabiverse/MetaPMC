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

#include <lib/private/shared/pmIndicesArithmeticDecoder.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmCornerTable.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class CornerConnectivityDecoder {
public:
  explicit CornerConnectivityDecoder(const int32_t valuesCount)
    : _valuesCount(valuesCount)
  {}
  virtual ~CornerConnectivityDecoder() = default;

  virtual Error init(const GeometryContext& geomCtx)
  {
    _indexCounter = 0;
    _prevIndexDelta = 0;
    _uniqueVertexPerEntry = false;
    return Error::OK;
  }

  Error decode(
    const GeometryContext& geomCtx,
    const bool useDedupCt,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& indices);

  virtual Error decodeWithGeomIndices(
    const GeometryContext& geomCtx,
    const bool useDedupCt,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& indices) = 0;

  int32_t decodedIndicesCount() const {
    return _indexCounter;
  }

  inline int32_t processEntry(IndicesArithmeticDecoder& dec);

  void setLog(LogStream& log) { _log.rdbuf(log.rdbuf()); }

protected:
  int32_t _valuesCount {0};
  int32_t _indexCounter {0};
  int32_t _prevIndexDelta {0};
  bool _uniqueVertexPerEntry {false};

  LogStream _log {nullptr};
};

class CornerConnectivityCornerBasedDecoder
  : public CornerConnectivityDecoder {
public:
  explicit CornerConnectivityCornerBasedDecoder(const int32_t valuesCount, bool useTraversal)
    : CornerConnectivityDecoder(valuesCount),
      _useTraversal(useTraversal)
  {}
  ~CornerConnectivityCornerBasedDecoder() = default;

  Error init(const GeometryContext& geomCtx) override final { return Error::OK; };

  Error decodeWithGeomIndices(
    const GeometryContext& geomCtx,
    const bool useDedupCt,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& indices) override final;

private:
  inline int32_t processLeftAdjacentCorners(
    const int32_t c0,
    const int32_t a0,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& indices);

  inline void processRightAdjacentCorners(
    const int32_t c0,
    const int32_t a0,
    int32_t visitedCornersCount,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& indices);

private:
  std::vector<bool> _cornerStates;
  const CornerTable* _geomCornerTable;

  bool _useTraversal;
  std::vector<int32_t> _cornerStack;
};

}  // namespace pmc
