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

#include <lib/private/attribute/pmAttributeArithmeticDecoder.hpp>
#include <lib/private/attribute/pmAttributePredictor.hpp>
#include <lib/private/attribute/pmAttributeTraverser.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/private/pmLogStream.hpp>
#include <lib/public/pmc/pmDecoder.hpp>

namespace pmc {

class AttributeDecoder {
public:
  AttributeDecoder() = default;
  AttributeDecoder(const AttributeDecoder&) = delete;
  AttributeDecoder& operator=(const AttributeDecoder&) = delete;
  virtual ~AttributeDecoder() = default;

  static Error parseMeshpartInfo(
    const ByteBuffer& ibuffer,
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    AttributeMeshpartInfo& meshpartInfo)
  {
    size_t headerByteCount = 0;
    AttributeIntraMeshpartHeader amph;
    return parseMeshpartInfo(ibuffer, sps, aps, amph, meshpartInfo, headerByteCount);
  }

  Error decode(
    const ByteBuffer& ibuffer,
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    const GeometryContext& geomCtx,
    AttributeMeshpart& attributeMeshpart);

  const AttributeMeshpartInfo& attributeMeshpartInfo() const
  {
    return _ctx->attributeMeshpartInfo();
  }

  Error status() const { return _status; }

protected:
  virtual Error createTraverser();

  static Error parseMeshpartInfo(
    const ByteBuffer& ibuffer,
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    AttributeIntraMeshpartHeader& amph,
    AttributeMeshpartInfo& meshpartInfo,
    size_t& headerByteCount);

  virtual Error decodeMeshpart(const GeometryContext& geomCtx) = 0;

  virtual Error
  init(const AttributeMeshpart& attributeMeshpart, const GeometryContext& geomCtx);

  Error fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const
  {
    return _ctx->fillMeshpartBuffers(buffers);
  }

  Error
  decodeAttributeValues();

  Error decodeAttributeValuesWithTraverser();

  Error decodeAttributeValuesWithoutTraverser();

  Error decodeAttribute(const int32_t attrIndex);

private:
  Error initLog(const AttributeMeshpartInfo& info);

protected:
  Error _status {Error::OK};
  AttributeIntraMeshpartHeader _amph;
  AttributeArithmeticDecoder _ad;
  std::unique_ptr<AttributePredictor> _predictor;
  std::unique_ptr<AttributeContext> _ctx;
  std::unique_ptr<AttributeBaseTraverser> _traverser;

  LogFileStream _log;
};

}  // namespace pmc
