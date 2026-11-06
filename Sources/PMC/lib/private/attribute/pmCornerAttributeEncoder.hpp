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
#include <lib/private/attribute/pmCornerAttributeContext.hpp>
#include <lib/private/shared/pmCornerConnectivityEncoder.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

#include <queue>

namespace pmc {

class CornerAttributeEncoder : public AttributeEncoder {
public:
  CornerAttributeEncoder() : AttributeEncoder()
  {
    _ctx.reset(_cornerAttrCtx = new CornerAttributeContext);
  }
  CornerAttributeEncoder(const CornerAttributeEncoder&) = delete;
  CornerAttributeEncoder& operator=(const CornerAttributeEncoder&) = delete;
  ~CornerAttributeEncoder() = default;

  Error computeAttributeBuffersAfterDecoding(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const override final;
  

  const int32_t* attributeIndicesAfterDecoding(
      const GeometryReorderingInfo& geomReordering) const override final {
    return _ctx->hasExplicitIndices() || !_ctx->hasDeduplicatedValues()
        ? _reordering.map().data()
        : geomReordering.cornerMap().data();
  }

protected:
  AttributeIndicesCodingStrategy computeIndicesCodingStrategy(
    const AttributeEncodingParameters& params) const override final;

private:
  Error init(const AttributeEncodingParameters& params) override final;

  Error encodeMeshpart(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering) override final;

  Error computeAttributeBuffersAfterDecodingExplicitIndices(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const;

  Error computeAttributeBuffersAfterDecodingImplicitIndices(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const;

private:
  std::unique_ptr<CornerConnectivityEncoder> _connectivityEncoder;
  CornerAttributeContext* _cornerAttrCtx{nullptr};

};

}  // namespace pmc
