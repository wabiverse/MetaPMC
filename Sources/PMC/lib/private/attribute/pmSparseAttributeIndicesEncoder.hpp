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
#include <lib/private/attribute/pmSparseAttributeContext.hpp>
#include <lib/private/attribute/pmSparseAttributePredictor.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmLogStream.hpp>
#include <lib/private/shared/pmIndicesArithmeticEncoder.hpp>
#include <lib/private/shared/pmReorderingInfo.hpp>

namespace pmc {

class SparseAttributeIndicesEncoder {
public:
  explicit SparseAttributeIndicesEncoder(
    const SparseAttributeContext& attributeCtx)
    : _attrCtx(attributeCtx)
  {}
  virtual ~SparseAttributeIndicesEncoder() = default;

  Error init();

  virtual Error encode(
    IndicesArithmeticEncoder& enc,
    const GeometryReorderingInfo& geomReordering);

  void setLog(LogStream& log) { _log.rdbuf(log.rdbuf()); }

protected:
  const SparseAttributeContext& _attrCtx;

  AttributeIndicesCodingStrategy _indicesCodingStrategy;

  LogStream _log {nullptr};
};

class SparseAttributeCreaseIndicesEncoder : public SparseAttributeIndicesEncoder {
public:
  explicit SparseAttributeCreaseIndicesEncoder(
    const SparseAttributeContext& attributeCtx)
    : SparseAttributeIndicesEncoder(attributeCtx)
  {
    _predictor =
      std::make_unique<SparseAttributeCreaseIndicesPredictor>(attributeCtx);
  }
  ~SparseAttributeCreaseIndicesEncoder() = default;

  Error encode(
    IndicesArithmeticEncoder& enc,
    const GeometryReorderingInfo& geomReordering) override final;

private:
  std::unique_ptr<SparseAttributeCreaseIndicesPredictor> _predictor;
};

}  // namespace pmc
