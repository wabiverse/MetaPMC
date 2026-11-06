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

#include <lib/private/geometry/pmGeometryCodingContext.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/geometry/pmGeometryReorderingInfo.hpp>
#include <lib/private/geometry/pmGeometrySorter.hpp>
#include <lib/private/geometry/pmGeometryStatistics.hpp>
#include <lib/private/pmConnectivityRegularizer.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

namespace pmc {
class GeometryEncoder {
public:
  GeometryEncoder() = default;
  GeometryEncoder(const GeometryEncoder&) = delete;
  GeometryEncoder& operator=(const GeometryEncoder&) = delete;
  ~GeometryEncoder() = default;

  static size_t estimateMaxEncodedSize(
    const GeometryMeshpart& geometry, const GeometryEncodingParameters& params);

  Error encode(
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    const GeometryMeshpart& geometry,
    ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params);

  Error encodeDeduplicatedGeometryConnectivity(ByteBuffer& outputBuffer);

  Error computeGeometryBuffersAfterDecoding(GeometryMeshpartBuffers& buffers);

  const int32_t* vertexIndicesAfterDecoding() const
  {
    return _reordering.vertexMap().data();
  }

  const int32_t* faceIndicesAfterDecoding() const
  {
    return _reordering.faceMap().data();
  }

  const int32_t* faceIndicesRotationsAfterDecoding() const
  {
    return _reordering.faceIndicesRotations().data();
  }

  Error status() const { return _status; }

  const GeometryMeshpartInfo& geometryMeshpartInfo() const
  {
    return _ctx.geometryMeshpartInfo();
  }

  const GeometryContext& geometryContext() const { return _ctx; }

  const GeometryReorderingInfo& geometryReorderingInfo() const
  {
    return _reordering;
  }

private:
  Error check(
    const GeometryMeshpart& geometry,
    const ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params) const;
  Error check(const GeometryMeshpart& geometry) const;
  Error check(const GeometryEncodingParameters& params) const;

  Error init(
    const GeometryMeshpart& geometry,
    const GeometryEncodingParameters& params);

  Error encodeMeshpartHeader(
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    GeometryIntraMeshpartHeader& gmph,
    ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params) const;

  Error encodeMeshpart(
    const SequenceParameterSet& sps,
    const GeometryIntraMeshpartHeader& gmph,
    SliceSizeTable& sliceSizes,
    ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params);

  Error updateEncCtx();

  Error divideMeshpartToSlices(
    const GeometryEncodingParameters& params);

  Error determineRepeatedCCs();

  Error determineCCindicesCodingStrategies(
    const GeometryEncodingParameters& params);

  Error checkDuplicatedPositions(const GeometryMeshpart& geometry);

  static Error updateGeometryContext(
    const GeometryReorderingInfo& geomReordering,
    GeometryContext& geomCtx);

  static Error updateGeometryReordering(
    const GeometryContext& geomCtx,
    GeometryReorderingInfo& geomReordering);

  static Error computeVertexToFaceMap(
    GeometryContext& geomCtx,
    const GeometryReorderingInfo* geomReordering = nullptr);

  static Error computeFaceToFaceMap(
    const GeometryReorderingInfo& geomReordering,
    GeometryContext& geomCtx);

  /** Computes a map indicating for each corner of index c
    * its new index after decoding cmap[c] */
  static Error computeCornerMap(
    const GeometryContext& geomCtx,
    GeometryReorderingInfo& geomReordering);

  static Box3<int32_t> computeBoundingBox(const GeometryMeshpart& geometry);

  static Vec3<int32_t> computeRange(const Box3<int32_t>& bbox);

  static bool decidePredictionSnapToPlane(
    const GeometryEncodingParameters& params,
    const ConnectivityRegularizer::SurfaceStats& stats);

private:
  GeometryContext _ctx;
  GeometryEncodingContext _encCtx;
  GeometryReorderingInfo _reordering;
  GeometryStatistics _stats;

  std::unique_ptr<GeometryBaseSorter> _sorter;

  Error _status {Error::OK};
};

}  // namespace pmc
