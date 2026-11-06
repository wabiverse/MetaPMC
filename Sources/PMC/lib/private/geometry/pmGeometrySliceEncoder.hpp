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

#include <lib/private/geometry/pmGeometryArithmeticEncoder.hpp>
#include <lib/private/geometry/pmGeometryCodingContext.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/geometry/pmGeometryPredictor.hpp>
#include <lib/private/geometry/pmGeometryReorderingInfo.hpp>
#include <lib/private/geometry/pmGeometrySorter.hpp>
#include <lib/private/geometry/pmGeometryStatistics.hpp>
#include <lib/private/geometry/pmGeometryTraverser.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/private/pmLogStream.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

#if PMC_CODEC_DUMP_STATS
#  include <map>
#endif  // PMC_CODEC_DUMP_STATS

namespace pmc {

class GeometrySliceBaseEncoder {
public:
  explicit GeometrySliceBaseEncoder(
    GeometryContext& meshpartCtx,
    GeometryEncodingContext& encCtx,
    GeometryReorderingInfo& reordering,
    GeometryBaseSorter& sorter,
    GeometryStatistics& stats)
    : _meshpartCtx(meshpartCtx), _encCtx(encCtx),
    _reordering(reordering), _sorter(sorter), _stats(stats)
  {}
  virtual ~GeometrySliceBaseEncoder() = default;

  Error encode(
    const SequenceParameterSet& sps,
    const GeometryIntraMeshpartHeader& gmph,
    ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params);

protected:
  virtual Error encodeSlice() = 0;

  virtual Error init(const GeometryEncodingParameters& params);

  Error initLog();

  Error encodeSliceHeader(
    const SequenceParameterSet& sps,
    const GeometryIntraMeshpartHeader& gmph,
    ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params) const;

  void encodeFaceDegree(const int32_t faceDegree);
  
  void encodeVertexIndex(
    const int32_t vertexIndex,
    const int32_t predVertexIndex,
    const int32_t localIndex,
    const int32_t ctxIndex);
  
  void encodeVertexIndex(
    const int32_t vertexIndex, 
    const int32_t (&predVertexIndices)[2]);

  void encodeVertexIndex(
    const int32_t vertexIndex, 
    const int32_t predVertexIndex);

  void encodeVertexPosition(const int32_t vertexIndex);

  void addToPredictorsCache(const int32_t vertexIndex);

  void addFace(const int32_t faceIndex);

  bool addVertex(const int32_t vertexIndex);

  void computeRepeatedCCpredictors();

  // Fill reordering info for non-first repeated CCs.
  Error fillRepeatedCCreordering();

protected:
  GeometryContext& _meshpartCtx;
  GeometryEncodingContext& _encCtx;
  GeometryReorderingInfo& _reordering;
  GeometryBaseSorter& _sorter;
  GeometryStatistics& _stats;
  GeometryArithmeticEncoder _ae;
  
  std::unique_ptr<GeometryBasePredictor> _predictor;
  std::unique_ptr<GeometryBaseTraverser> _traverser;
  TraversalStrategy _traversalStrategy;

#if PMC_CODEC_DUMP_STATS
  std::map<int32_t, int32_t> _freqs[5][8];
#endif  // PMC_CODEC_DUMP_STATS

  Error _status {Error::OK};

  LogFileStream _log;
};

}  // namespace pmc
