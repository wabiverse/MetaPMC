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
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/public/pmc/pmDecoder.hpp>

namespace pmc {
class GeometryDecoder {
public:
  GeometryDecoder() = default;
  GeometryDecoder(const GeometryDecoder&) = delete;
  GeometryDecoder& operator=(const GeometryDecoder&) = delete;
  ~GeometryDecoder() = default;

  static Error parseMeshpartInfo(
    const ByteBuffer& ibuffer,
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    ImplGeomMeshpartInfo& meshpartInfo)
  {
    size_t headerByteCount = 0;
    GeometryIntraMeshpartHeader gmph;
    return parseMeshpartInfo(ibuffer, sps, gps, gmph, meshpartInfo, headerByteCount);
  }

  Error decode(
    const ByteBuffer& ibuffer,
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    GeometryMeshpart& geometryMeshpart);

  Error status() const { return _status; }

  const GeometryMeshpartInfo& geometryMeshpartInfo() const
  {
    return _ctx.geometryMeshpartInfo();
  }

  const GeometryContext& geometryContext() const { return _ctx; }

private:
  static Error parseMeshpartInfo(
    const ByteBuffer& ibuffer,
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    GeometryIntraMeshpartHeader& gmph,
    ImplGeomMeshpartInfo& meshpartInfo,
    size_t& headerByteCount);
  
  Error init(const ImplGeomMeshpartInfo& meshpartInfo);

  Error decodeMeshpart(
    ByteBuffer& ibuffer,
    const SequenceParameterSet& sps);

  Error undoGeometryDeduplication(ByteBuffer inputBuffer);

  static Error updateGeometryContext(
    GeometryContext& geomCtx);

  static Error computeVertexToFaceMap(
    GeometryContext& geomCtx);

  Error fillMeshpartBuffers(GeometryMeshpart& geometryMeshpart);

private:
  GeometryIntraMeshpartHeader _gmph;
  GeometryContext _ctx;
  GeometryDecodingContext _decCtx;

  Error _status {Error::OK};
};

}  // namespace pmc
