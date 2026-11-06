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

#include <lib/private/attribute/pmAttributeEncoder.hpp>
#include <lib/private/attribute/pmFaceAttributeConnectivityEncoder.hpp>
#include <lib/private/attribute/pmFaceAttributeContext.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

namespace pmc {

class FaceAttributeEncoder : public AttributeEncoder {
public:
  FaceAttributeEncoder() : AttributeEncoder()
  {
    _ctx.reset(_faceAttrCtx = new FaceAttributeContext);
  }
  FaceAttributeEncoder(const FaceAttributeEncoder&) = delete;
  FaceAttributeEncoder& operator=(const FaceAttributeEncoder&) = delete;
  ~FaceAttributeEncoder() = default;

  Error computeAttributeBuffersAfterDecoding(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const override final;

  const int32_t* attributeIndicesAfterDecoding(
    const GeometryReorderingInfo& geomReordering) const override final {
    if (_ctx->geomCtx()->connectivityRegularized()) {
      return _ctx->hasExplicitIndices()
        ? _reordering.map().data()
        : geomReordering.faceMapCR().data();
    } else {
      return _ctx->hasDeduplicatedValues()
        ? geomReordering.faceMap().data()
        : _reordering.map().data();
    }
  }

private:
  Error init(const AttributeEncodingParameters& params) override final;

  Error encodeMeshpart(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering) override final;

  Error computeAttributeBuffersAfterDecodingConnReg(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const;

private:
  std::unique_ptr<FaceAttributeConnectivityEncoder> _connectivityEncoder;
  FaceAttributeContext* _faceAttrCtx{nullptr};

};

}  // namespace pmc
