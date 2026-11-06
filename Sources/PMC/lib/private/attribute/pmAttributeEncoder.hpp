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

#include <lib/private/attribute/pmAttributeArithmeticEncoder.hpp>
#include <lib/private/attribute/pmAttributePredictor.hpp>
#include <lib/private/attribute/pmAttributeTraverser.hpp>
#include <lib/private/shared/pmReorderingInfo.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/geometry/pmGeometryReorderingInfo.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/private/pmLogStream.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

#if PMC_CODEC_DUMP_STATS
#include <map>
#endif  // PMC_CODEC_DUMP_STATS

namespace pmc {

class AttributeEncoder {
public:
  AttributeEncoder() = default;
  AttributeEncoder(const AttributeEncoder&) = delete;
  AttributeEncoder& operator=(const AttributeEncoder&) = delete;
  virtual ~AttributeEncoder() = default;

  static size_t estimateMaxEncodedSize(
    const AttributeMeshpart& attribute,
    const AttributeEncodingParameters& params);

  Error encode(
    const AttributeMeshpart& attributeMeshpart,
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    ByteBuffer& outputBuffer,
    const AttributeEncodingParameters& params);

  virtual Error computeAttributeBuffersAfterDecoding(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const = 0;

  virtual const int32_t* attributeIndicesAfterDecoding(const GeometryReorderingInfo&) const = 0;


protected:
  virtual Error init(const AttributeEncodingParameters& params);

  virtual Error createTraverser(const AttributeEncodingParameters& params);
  virtual TraversalStrategy computeTraversalStrategy(const AttributeEncodingParameters& params) const;

  virtual AttributeIndicesCodingStrategy computeIndicesCodingStrategy(
    const AttributeEncodingParameters& params) const;

  Error encodeAttributeValues(const GeometryReorderingInfo& geomReordering);

  Error encodeAttributeValuesWithTraverser(const GeometryReorderingInfo& geomReordering);

  Error encodeAttributeValuesWithoutTraverser(const GeometryReorderingInfo& geomReordering);

  void encodeAttribute(
    const int32_t attrIndex,
    const GeometryReorderingInfo& geomReordering);

private:
  virtual Error encodeMeshpart(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering) = 0;

  Error check(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const ByteBuffer& outputBuffer,
    const AttributeEncodingParameters& params) const;

  Error check(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx) const;

  Error check(
    const AttributeEncodingParameters& params,
    const AttributeMeshpartInfo& attributeMeshpartInfo) const;

  Error encodeMeshpartHeader(
    const AttributeMeshpartInfo& info,
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    ByteBuffer& outputBuffer,
    const AttributeEncodingParameters& params);

  Error initLog(const AttributeMeshpartInfo& info);

  static ABox computeBoundingBox(const AttributeMeshpart& attributeMeshpart);
  static AVec computeRangeBits(int32_t componentsPerVector, const ABox& bbox);

protected:
  Error _status {Error::OK};
  AttributeIntraMeshpartHeader _amph;
  AttributeArithmeticEncoder _ae;
  std::unique_ptr<AttributePredictor> _predictor;
  std::unique_ptr<AttributeBaseTraverser> _traverser;
  std::unique_ptr<AttributeContext> _ctx;
  ReorderingInfo _reordering;

#if PMC_CODEC_DUMP_STATS
  std::map<int32_t, int32_t> _freqs[5];
#endif  // PMC_CODEC_DUMP_STATS

  LogFileStream _log;
};

}  // namespace pmc
