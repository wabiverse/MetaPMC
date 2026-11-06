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
#include <lib/private/attribute/pmSparseAttributeContext.hpp>
#include <lib/private/attribute/pmSparseAttributePredictor.hpp>
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmLogStream.hpp>
#include <lib/private/shared/pmIndicesArithmeticDecoder.hpp>

namespace pmc {

class SparseAttributeIndicesDecoder {
public:
  explicit SparseAttributeIndicesDecoder(
    SparseAttributeContext& attributeCtx)
    : _attrCtx(attributeCtx)
  {}
  virtual ~SparseAttributeIndicesDecoder() = default;

  Error init();

  virtual Error decode(IndicesArithmeticDecoder& dec);

  void setLog(LogStream& log) { _log.rdbuf(log.rdbuf()); }

protected:
  SparseAttributeContext& _attrCtx;

  LogStream _log {nullptr};
};

class SparseAttributeCreaseIndicesDecoder : public SparseAttributeIndicesDecoder {
public:
  explicit SparseAttributeCreaseIndicesDecoder(
    SparseAttributeContext& attributeCtx)
    : SparseAttributeIndicesDecoder(attributeCtx)
  {
     _predictor =
      std::make_unique<SparseAttributeCreaseIndicesPredictor>(attributeCtx);
  }
  ~SparseAttributeCreaseIndicesDecoder() = default;

  Error decode(IndicesArithmeticDecoder& dec);

private:
  std::unique_ptr<SparseAttributeCreaseIndicesPredictor> _predictor;
};

}  // namespace pmc
