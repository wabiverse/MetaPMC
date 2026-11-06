/*
 * Copyright (c) 2025, Alliance for Open Media. All rights reserved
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
struct IndicesArithmeticCodingContext {
  Error init();

  void dump(LogStream& log) const;

  ArithmeticContext indexIsNewCtx;

  static constexpr int32_t kNumSeamContexts = 3;
  ArithmeticContext indexIsSameCtx[2 + kNumSeamContexts];

  ACExpGolombContext<3> indexCtxs[3];
  ACExpGolombContext<2> predictorIndexCtxs[3];
};
}  // namespace pmc
