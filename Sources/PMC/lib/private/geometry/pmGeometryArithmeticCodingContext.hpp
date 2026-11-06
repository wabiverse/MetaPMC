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

#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmArithmeticCodingUtils.hpp>
#include <lib/private/pmLogStream.hpp>

#include <algorithm>

namespace pmc {
struct GeometryArithmeticCodingContext {
  void init(
    const GeometryContext& geomCtx,
    const GeometrySliceInfo& sliceInfo,
    const bool groupCtx,
    const bool flipSign);

  void dump(LogStream& log) const;

  ArithmeticContext ffanAddCtxs0[16][5];
  ArithmeticContext ffanAddCtxs1[16];

  static constexpr int32_t numPrioCtx = 4;
  ArithmeticContext ffanSizeCtxs[7 + 6 + (5 + 4 + 3 + 2 + 1) * numPrioCtx];
  static int32_t getffanSizeCtxIdx(int32_t prio, int32_t vertexDegree)
  {
    const auto setIdx = std::min(std::abs(vertexDegree), 7);
    if (setIdx < 2) {
      return 7 * setIdx;
    } else {
      const auto pctx = std::clamp((prio - 35) >> 2, 0, numPrioCtx - 1);
      const int32_t setIdxRev = 7 - setIdx;
      const int32_t z = setIdxRev * (setIdxRev + 1) >> 1;
      return 7 + 6 + setIdxRev * pctx + (15 - z) * numPrioCtx;
    }
  }

  int32_t getResidualCtxIndex(
    const Vec3<int32_t>& residual,
    const int32_t k,
    const int32_t ctxIndex) const
  {
    const auto bucket = predictorBuckets[ctxIndex];
    if (!isGroupCtx) {
      return bucket;
    }

    auto group = residueGroup[k];
    if (isSameHighOutlierResidual) {
      // Use high residual group if a known sibling residual component is high,
      // for example, when X or Y is high, then use high residual group for Z
      // and disregard its previously assigned group.
      if ((k > 0 && std::abs(residual[0]) >= kHighGroupCtxThr) ||
          (k > 1 && std::abs(residual[1]) >= kHighGroupCtxThr)) {
        group = 2;
      }
    }
    return 3 * bucket + group;
  }

  ArithmeticContext ffanSizeExpGolombCtx;
  ACExpGolombContext<2> faceDegreeCtxs;
  ArithmeticContext regularizedEdgeCtxs[5];
  ArithmeticContext configCtxs[5][8];
  ArithmeticContext vertexStateCtx;

  ArithmeticContext vertexIndexPredCtx;
  ArithmeticContext vertexIndexDirectionCtx;
  ACExpGolombContext<3> vertexLocalIndexCtxs[3];

  ArithmeticContext remainingVerticesStateCtx[16];

  ACExpGolombContext<2> singlewayPredictionWeightsCtx;
  ACExpGolombContext<2> multiwayPredictionWeightsCtx;

  static constexpr int32_t residualCtxCount = 7;
  ArithmeticContext predictorIndexCtxs[residualCtxCount][8][3];
  ACExpGolombContext<3,6> residualCtxs[6];
  
  ArithmeticContext isNewPositionCtx;
  ACExpGolombContext<3> oldPositionDeltaIndexCtx;

  ArithmeticContext predictionRefinementModeCtx;
  ArithmeticContext rotationRefinementSignCtx;

  bool isGroupCtx {false};
  bool isSameHighOutlierResidual {false};
  static constexpr int32_t kLowGroupCtxThr {1};
  static constexpr int32_t kHighGroupCtxThr {3};
  std::array<int32_t, residualCtxCount> predictorBuckets {0};
  Vec3<int32_t> residueGroup {0};
  bool isFlipSign {false};
  Vec3<int32_t> flipSign {0};
};
}  // namespace pmc
