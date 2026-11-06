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
#include <lib/private/attribute/pmVertexAttributeConnectivityEncoder.hpp>
#include <lib/private/attribute/pmVertexAttributeContext.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

namespace pmc {

class VertexAttributeEncoder : public AttributeEncoder {
public:
  VertexAttributeEncoder() : AttributeEncoder()
  {
    _ctx.reset(_vertexAttrCtx = new VertexAttributeContext);
  }
  VertexAttributeEncoder(const VertexAttributeEncoder&) = delete;
  VertexAttributeEncoder& operator=(const VertexAttributeEncoder&) = delete;
  ~VertexAttributeEncoder() = default;

  Error computeAttributeBuffersAfterDecoding(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const override final;

  const int32_t* attributeIndicesAfterDecoding(
      const GeometryReorderingInfo& geomReordering) const override final {
    return _ctx->hasExplicitIndices() || !_ctx->hasDeduplicatedValues()
        ? _reordering.map().data()
        : geomReordering.vertexMap().data();
  }

private:
  Error init(const AttributeEncodingParameters& params) override final;

  TraversalStrategy computeTraversalStrategy(
    const AttributeEncodingParameters& params) const override final;
  
  AttributeIndicesCodingStrategy computeIndicesCodingStrategy(
    const AttributeEncodingParameters& params) const override final;

  Error encodeMeshpart(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering) override final;

private:
  bool needsTraversal(const AttributeEncodingParameters& params) const;

  std::unique_ptr<VertexAttributeConnectivityEncoder> _connectivityEncoder;
  VertexAttributeContext* _vertexAttrCtx{nullptr};

};

}  // namespace pmc
