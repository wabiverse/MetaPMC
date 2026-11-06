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

#include <lib/private/pmArithmeticCodingUtils.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {
struct AttributeArithmeticCodingContext {
  Error init(const int32_t dim, const int32_t firstComponent = 0);

  void dump(LogStream& log) const;

  bool _hasOutlierResidualComponent;
  int32_t _restrictedOutlierResidualComponent;

  ACExpGolombContext<2> singlewayPredictionWeightsCtx;
  ACExpGolombContext<2> multiwayPredictionWeightsCtx;

  ArithmeticContext predictorIndexCtxs[8][3];
  ACExpGolombContext<3, 6> residualCtxs[8];
  std::vector<ArithmeticContext> residualFLCtxs;
};
}  // namespace pmc
