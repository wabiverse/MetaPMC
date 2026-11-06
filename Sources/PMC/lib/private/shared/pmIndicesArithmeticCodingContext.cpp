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

#include <lib/private/shared/pmIndicesArithmeticCodingContext.hpp>

namespace pmc {
Error
IndicesArithmeticCodingContext::init()
{
  indexIsNewCtx.reset();

  for (auto& ctx : indexIsSameCtx) {
    ctx.reset();
  }

  for (auto& ctx : indexCtxs) {
    ctx.init(1);
  }

  for (auto& ctx : predictorIndexCtxs) {
    ctx.init(1);
  }

  return Error::OK;
}

void
IndicesArithmeticCodingContext::dump(LogStream& log) const
{
  log << "\t indexIsNewCtx = " << indexIsNewCtx._probability
      << '\n';

  log << "\t indexIsSameCtx = ";
  for (const auto& ctx : indexIsSameCtx) {
    log << ctx._probability << ' ';
  }
  log << '\n';

  log << "\t indexCtxs = ";
  for (const auto& ctx : indexCtxs) {
    ctx.dump(log);
  }
  log << '\n';

  log << "\t predictorIndexCtxs = ";
  for (const auto& ctx : predictorIndexCtxs) {
    ctx.dump(log);
  }
  log << '\n';
}

}  // namespace pmc
