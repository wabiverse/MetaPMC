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

#include <lib/private/geometry/pmGeometryArithmeticDecoder.hpp>
#include <lib/private/geometry/pmGeometryCodingContext.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/geometry/pmGeometryPredictor.hpp>
#include <lib/private/geometry/pmGeometryTraverser.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/private/pmLogStream.hpp>
#include <lib/public/pmc/pmDecoder.hpp>

namespace pmc {

class GeometrySliceBaseDecoder {
public:
  explicit GeometrySliceBaseDecoder(
    const GeometryIntraMeshpartHeader& gmph,
    const GeometryIntraSliceHeader& gsh,
    GeometryContext& meshpartCtx,
    GeometryDecodingContext& decCtx)
    : _gmph(gmph), _gsh(gsh), 
    _meshpartCtx(meshpartCtx), _decCtx(decCtx)
  {}
  virtual ~GeometrySliceBaseDecoder() = default;

  static Error parseSliceHeader(
    const ByteBuffer& ibuffer,
    const GeometryContext& meshpartCtx,
    const SequenceParameterSet& sps,
    const GeometryIntraMeshpartHeader& gmph,
    GeometryIntraSliceHeader& gsh,
    GeometryDecodingContext& decCtx,
    size_t& headerByteCount);

  Error decode(ByteBuffer& payloadBuffer);

protected:
  virtual Error decodeSlice() = 0;

  virtual Error init();

  Error initLog();

  int32_t decodeFaceDegree();

  int32_t decodeVertexIndex(
    const int32_t predVertexIndex,
    const int32_t ctxIndex = 0);

  int32_t decodeVertexIndex(const int32_t (&predVertexIndices)[2]);

  void decodeVertexPosition(const int32_t vertexIndex);

  void addToPredictorsCache(const int32_t vertexIndex);

  void computeRepeatedCCpredictors();

  Error fillRepeatedCCfaceIndices();

protected:
  const GeometryIntraMeshpartHeader& _gmph;
  const GeometryIntraSliceHeader& _gsh;
  GeometryContext& _meshpartCtx;
  GeometryDecodingContext& _decCtx;
  GeometryArithmeticDecoder _ad;

  std::unique_ptr<GeometryBasePredictor> _predictor;
  std::unique_ptr<GeometryBaseTraverser> _traverser;

  Error _status {Error::OK};

  LogFileStream _log;
};

}  // namespace pmc
