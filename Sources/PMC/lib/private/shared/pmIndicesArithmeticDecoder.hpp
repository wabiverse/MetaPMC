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

#include <lib/private/shared/pmIndicesArithmeticCodingContext.hpp>
#include <lib/private/pmArithmeticCodec.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class IndicesArithmeticDecoder {
public:
  IndicesArithmeticDecoder(ArithmeticDecoder& dec) : _dec(dec) {}
  IndicesArithmeticDecoder(const IndicesArithmeticDecoder&) = delete;
  IndicesArithmeticDecoder&
  operator=(const IndicesArithmeticDecoder&) = delete;
  ~IndicesArithmeticDecoder() = default;

  bool decodeIndexIsNew()
  {
    return _dec.decode(_ctx.indexIsNewCtx);
  }

  bool decodeIsInitCrease()
  {
    return _dec.decode(_ctx.indexIsNewCtx);
  }

  int32_t decodeIndexDelta(
    const int32_t ctxIndex = 0,
    const bool signedInt = true)
  {
    assert(ctxIndex >= 0 && ctxIndex < 3);
    int32_t deltaIndex = 0;
    decodeACExpGolombScalar(
      deltaIndex, _ctx.indexCtxs[ctxIndex], 0, _dec, 0, signedInt);
    return deltaIndex;
  }

  int32_t decodeIndexDelta(
    int32_t lastIndexDelta,
    const int32_t indexCounter,
    const int32_t ctxIndex = 0,
    const bool signedInt = true)
  {
    assert(ctxIndex >= 0 && ctxIndex < 3);
    const bool invert = 2 * lastIndexDelta >= indexCounter;
    if (invert) {
      lastIndexDelta = indexCounter - 1 - lastIndexDelta;
    }

    int32_t codedDelta = 0;
    decodeACExpGolombScalar(
      codedDelta, _ctx.indexCtxs[ctxIndex], 0, _dec, 0, signedInt);
    const auto indexDelta = std::abs(codedDelta) > lastIndexDelta
      ? 2 * std::abs(codedDelta) + (codedDelta >> 31)
      : lastIndexDelta + codedDelta;

    return invert ? indexCounter - 1 - indexDelta : indexDelta;
  }

  int32_t decodePredictorIndex(
    const int32_t ctxIndex, const bool signedInt = true)
  {
    assert(ctxIndex >= 0 && ctxIndex < 3);
    int32_t predictorIndex = 0;
    decodeACExpGolombScalar(
      predictorIndex, _ctx.predictorIndexCtxs[ctxIndex], 0, _dec, 0, signedInt);
    return predictorIndex;
  }

  bool decodeIndexIsSame(const int32_t ctxIndex)
  {
    assert(ctxIndex >= 0 && ctxIndex < 2 + _ctx.kNumSeamContexts);
    return _dec.decode(_ctx.indexIsSameCtx[ctxIndex]);
  }

  IndicesArithmeticCodingContext& ctx() { return _ctx; }

  void dump(LogStream& log) const { _ctx.dump(log); }

private:
  IndicesArithmeticCodingContext _ctx;
  ArithmeticDecoder& _dec;
};

}  // namespace pmc
