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

#include <lib/private/geometry/pmGeometryArithmeticCodingContext.hpp>

namespace pmc {
void
GeometryArithmeticCodingContext::init(
  const GeometryContext& geomCtx,
  const GeometrySliceInfo& sliceInfo,
  const bool groupCtx,
  const bool flipSign)
{
  for (auto& ctxArray : ffanAddCtxs0) {
    for (auto& ctx : ctxArray) {
      ctx.reset();
    }
  }
  for (auto& ctx : ffanAddCtxs1) {
    ctx.reset();
  }
  for (auto& ctx : ffanSizeCtxs) {
    ctx.reset();
  }
  ffanSizeExpGolombCtx.reset();
  for (auto& ctxArray : configCtxs) {
    for (auto& ctx : ctxArray) {
      ctx.reset();
    }
  }

  for (auto& ctx : remainingVerticesStateCtx) {
    ctx.reset();
  }
  vertexStateCtx.reset();

  for (auto& ctx : regularizedEdgeCtxs) {
    ctx.reset();
  }

  vertexIndexPredCtx.reset();

  faceDegreeCtxs.init(1);
  vertexIndexDirectionCtx.reset();
  for (auto& ctx : vertexLocalIndexCtxs) {
    ctx.init(1);
  }

  singlewayPredictionWeightsCtx.init(1);

  multiwayPredictionWeightsCtx.init(1);

  for (auto& ctxs : predictorIndexCtxs) {
    for (auto& ctx : ctxs) {
      for (auto& c : ctx) {
        c.reset();
      }
    }
  }

  // The size includes residual components XYZ and a special entry for
  // residual of the more accurate prediction coordinate (snapped to plane).
  constexpr int32_t kResidualCtxSize = 3 + 1;
  for (auto& ctx : residualCtxs) {
    ctx.init(kResidualCtxSize);
  }

  if (groupCtx) {
    predictorBuckets = {0, 0, 0, 0, 0, 1, 1};
  } else {
    predictorBuckets = {0, 1, 2, 3, 4, 5, 5};
  }

  residueGroup = {0};

  isNewPositionCtx.reset();
  oldPositionDeltaIndexCtx.init(1);

  predictionRefinementModeCtx.reset();
  rotationRefinementSignCtx.reset();

  isGroupCtx = groupCtx;
  isSameHighOutlierResidual =
    geomCtx.geometryMeshpartInfo().sameHighOutlierResidual;
  isFlipSign = flipSign;
}

void
GeometryArithmeticCodingContext::dump(LogStream& log) const
{
  log << "\t ffanAddContexts0 = ";
  for (const auto& ctxArray : ffanAddCtxs0) {
    for (const auto& ctx : ctxArray) {
      log << ctx._probability << ' ';
    }
  }
  log << '\n';

  log << "\t ffanAddContexts1 = ";
  for (const auto& ctx : ffanAddCtxs1) {
    log << ctx._probability << ' ';
  }
  log << '\n';

  log << "\t ffanSizeContexts = ";
  for (const auto& ctx : ffanSizeCtxs) {
    log << ctx._probability << ' ';
  }
  log << '\n';

  log << "\t ffanSizeExpGolombContext = " << ffanSizeExpGolombCtx._probability
      << '\n';

  log << "\t faceDegreeContexts = ";
  faceDegreeCtxs.dump(log);
  log << '\n';

  log << "\t configContexts = ";
  for (const auto& ctxArray : configCtxs) {
    for (const auto& ctx : ctxArray) {
      log << ctx._probability << ' ';
    }
  }
  log << '\n';

  log << "\t vertexStateContext = " << vertexStateCtx._probability << '\n';

  log << "\t regularizedEdgeContexts = ";
  for (const auto& ctx : regularizedEdgeCtxs) {
    log << ctx._probability << ' ';
  }
  log << '\n';

  log << "\t vertexIndexPredContext = " << vertexIndexPredCtx._probability << '\n';

  log << "\t remainingVerticesStateContext = ";
  for (const auto& ctx : remainingVerticesStateCtx) {
    log << ctx._probability << ' ';
  }
  log << '\n';

  log << "\t vertexIndexDirectionContext = "
      << vertexIndexDirectionCtx._probability << '\n';

  log << "\t vertexLocalIndexContexts = ";
  for (const auto& ctx : vertexLocalIndexCtxs) {
    ctx.dump(log);
  }
  log << '\n';

  log << "\t geometrySinglewayPredictionWeightsContext = ";
  singlewayPredictionWeightsCtx.dump(log);
  log << '\n';

  log << "\t geometryMultiwayPredictionWeightsContext = ";
  multiwayPredictionWeightsCtx.dump(log);
  log << '\n';

  log << "\t geometryPredictorContexts = ";
  for (const auto& ctxs : predictorIndexCtxs) {
    for (const auto& ctx : ctxs) {
      for (const auto& c : ctx) {
        log << c._probability << ' ';
      }
    }
    log << '\n';
  }
  log << '\n';

  log << "\t residualContexts = ";
  for (const auto& ctx : residualCtxs) {
    ctx.dump(log);
  }
  log << '\n';

  log << "\t isNewPositionContext = "
      << isNewPositionCtx._probability << '\n';

  log << "\t oldPositionDeltaIndexContext = ";
  oldPositionDeltaIndexCtx.dump(log);
  log << '\n';

  log << "\t predictionRefinementModeContext = "
      << predictionRefinementModeCtx._probability << '\n';

  log << "\t rotationRefinementSignContext = "
      << rotationRefinementSignCtx._probability << '\n';
}

}  // namespace pmc
