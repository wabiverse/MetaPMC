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

#include <lib/private/attribute/pmAttributeArithmeticCodingContext.hpp>

namespace pmc {
Error
AttributeArithmeticCodingContext::init(
  const int32_t dim, const int32_t firstComponent)
{
  singlewayPredictionWeightsCtx.init(1);

  multiwayPredictionWeightsCtx.init(1);

  for (auto& ctxs : predictorIndexCtxs) {
    for (auto& ctx : ctxs) {
      ctx.reset();
    }
  }

  int32_t localProhibited = -1;
  if (_restrictedOutlierResidualComponent >= 0) {
    // A specific global component index is prohibited from being an outlier.
    // Check if this prohibited component falls within the current batch.
    if (
      _restrictedOutlierResidualComponent >= firstComponent
      && _restrictedOutlierResidualComponent < firstComponent + dim) {
      // Map the global prohibited index into local batch-relative space.
      localProhibited = _restrictedOutlierResidualComponent - firstComponent;
    } else {
      // The prohibited component lies in a different batch, so no component
      // in the current batch is prohibited. Sibling checking remains enabled (-1).
      localProhibited = -1;
    }
  } else {
    // Negative values represent states without a single component restriction:
    // -1 = sibling outlier checking enabled, no component prohibited.
    // -2 = sibling outlier checking completely disabled.
    // We must preserve these state flags as they are.
    localProhibited = _restrictedOutlierResidualComponent;
  }

  for (auto& ctx : residualCtxs) {
    ctx.init(dim + (_hasOutlierResidualComponent ? 1 : 0));
    ctx.hasOutlierComponent = _hasOutlierResidualComponent;
    ctx.restrictedOutlierComponent = localProhibited;
  }

  residualFLCtxs.resize(dim * MaxAttributeMeshpartRangeLog2);
  for (auto& ctx : residualFLCtxs) {
    ctx.reset();
  }

  return Error::OK;
}

void
AttributeArithmeticCodingContext::dump(LogStream& log) const
{
  log << "\t singlewayPredictionWeightsCtx = ";
  singlewayPredictionWeightsCtx.dump(log);
  log << '\n';

  log << "\t multiwayPredictionWeightsCtx = ";
  multiwayPredictionWeightsCtx.dump(log);
  log << '\n';

  log << "\t predictorCtxs = ";
  for (const auto& ctxs : predictorIndexCtxs) {
    for (const auto& ctx : ctxs) {
      log << ctx._probability << ' ';
    }
    log << '\n';
  }
  log << '\n';

  log << "\t residualCtxs = ";
  for (const auto& ctx : residualCtxs) {
    ctx.dump(log);
  }
  log << '\n';
}

}  // namespace pmc
