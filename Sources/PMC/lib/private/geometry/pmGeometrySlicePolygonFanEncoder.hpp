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

#include <lib/private/geometry/pmGeometrySliceEncoder.hpp>

namespace pmc {

class GeometrySlicePolygonFanEncoder : public GeometrySliceBaseEncoder {
public:
  explicit GeometrySlicePolygonFanEncoder(
    GeometryContext& meshpartCtx,
    GeometryEncodingContext& encCtx,
    GeometryReorderingInfo& reordering,
    GeometryBaseSorter& sorter,
    GeometryStatistics& stats)
    : GeometrySliceBaseEncoder(
      meshpartCtx, encCtx, reordering, sorter, stats)
  {}
  ~GeometrySlicePolygonFanEncoder() = default;

private:
  Error init(const GeometryEncodingParameters& params) override final;

  Error encodeSlice() override final;

  void computeFFans(const int32_t pivot);

  void computeFFanVertexCount();

  void computeFFanVertices();

  void computeFFanVertexStates(const bool reverseOrder);

  int32_t computeTFanConfig(
    const bool isANew,
    const bool isBNew,
    const bool isAEqualRight,
    const bool isBEqualLeft);

  void encodeFFanSize(const int32_t pivot);

  void encodeFFanFaceDegrees();

  void encodeTFanConnectivity(
    const int32_t pivot,
    const int32_t contextIndex,
    int32_t& config);

  void encodeFFanConnectivity(
    const int32_t pivot,
    const int32_t contextIndex,
    int32_t& config);

  void encodeFFanRegEdges(const int32_t pivot);

  void encodeFFanPositions(const int32_t config);

  void updateFFanPriorities(const int32_t pivot);
};

}  // namespace pmc
