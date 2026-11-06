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
#include <lib/private/attribute/pmSparseAttributeIndicesEncoder.hpp>
#include <lib/private/attribute/pmSparseAttributeContext.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

namespace pmc {

class SparseAttributeEncoder : public AttributeEncoder {
public:
  SparseAttributeEncoder() : AttributeEncoder()
  {
    _ctx.reset(_sparseAttrCtx = new SparseAttributeContext);
  }
  SparseAttributeEncoder(const SparseAttributeEncoder&) = delete;
  SparseAttributeEncoder& operator=(const SparseAttributeEncoder&) = delete;
  ~SparseAttributeEncoder() = default;

  Error computeAttributeBuffersAfterDecoding(
    const GeometryReorderingInfo& geomReordering,
    AttributeMeshpartBuffers& buffers) const override final;

  const int32_t* attributeIndicesAfterDecoding(
      const GeometryReorderingInfo& geomReordering) const override final {
        return _reordering.map().data();
  }

private:
  Error init(const AttributeEncodingParameters& params) override final;

  Error createTraverser(const AttributeEncodingParameters&) override final;

  Error encodeMeshpart(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering) override final;

private:
  std::unique_ptr<SparseAttributeIndicesEncoder> _indicesEncoder;
  SparseAttributeContext* _sparseAttrCtx{nullptr};

};

}  // namespace pmc
