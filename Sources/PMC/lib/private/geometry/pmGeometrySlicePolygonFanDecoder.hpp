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

#include <lib/private/geometry/pmGeometrySliceDecoder.hpp>

namespace pmc {

class GeometrySlicePolygonFanDecoder : public GeometrySliceBaseDecoder {
public:
  explicit GeometrySlicePolygonFanDecoder(
    const GeometryIntraMeshpartHeader& gmph,
    const GeometryIntraSliceHeader& gsh,
    GeometryContext& meshpartCtx,
    GeometryDecodingContext& decCtx)
    : GeometrySliceBaseDecoder(gmph, gsh, meshpartCtx, decCtx)
    {}
  ~GeometrySlicePolygonFanDecoder() = default;

private:
  Error init() override final;

  Error decodeSlice() override final;

  void computeFaceIndices(const int32_t pivot);

  void decodeFFanSize(const int32_t pivot);

  void decodeFFanFaceDegrees();

  int32_t decodeTFanConfig(
    const int32_t contextIndex,
    bool& isANew,
    bool& isBNew,
    bool& isAEqualRight,
    bool& isBEqualLeft);

  int32_t decodeTFanConnectivity(
    const int32_t pivot,
    const int32_t ctxIndex);

  void decodeFFanConnectivity(
    const int32_t pivot,
    const int32_t ctxIndex,
    int32_t& config);

  void decodeFFanRegEdges(const int32_t pivot);

  void decodeFFanPositions(const int32_t config);

  void updateFFanPriorities(const int32_t pivot);
};

}  // namespace pmc
