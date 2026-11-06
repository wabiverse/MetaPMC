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

#include <lib/private/attribute/pmAttributeDecoder.hpp>
#include <lib/private/attribute/pmSparseAttributeIndicesDecoder.hpp>
#include <lib/private/attribute/pmSparseAttributeContext.hpp>
#include <lib/public/pmc/pmDecoder.hpp>

namespace pmc {

class SparseAttributeDecoder : public AttributeDecoder {
public:
  SparseAttributeDecoder() : AttributeDecoder()
  {
    _ctx.reset(_sparseAttrCtx = new SparseAttributeContext);
  }
  SparseAttributeDecoder(const SparseAttributeDecoder&) = delete;
  SparseAttributeDecoder& operator=(const SparseAttributeDecoder&) = delete;
  ~SparseAttributeDecoder() = default;

private:
  Error init(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx) override final;

  Error createTraverser() override final;

  Error decodeMeshpart(const GeometryContext& geomCtx) override final;

  std::unique_ptr<SparseAttributeIndicesDecoder> _indicesDecoder;
  SparseAttributeContext* _sparseAttrCtx{nullptr};
};

}  // namespace pmc
