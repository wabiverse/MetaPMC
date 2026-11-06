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
#include <lib/private/pmLogStream.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

namespace pmc {

class IndicesArithmeticEncoder {
public:
  explicit IndicesArithmeticEncoder(ArithmeticEncoder& enc) : _enc(enc) {}
  IndicesArithmeticEncoder(const IndicesArithmeticEncoder&) = delete;
  IndicesArithmeticEncoder&
  operator=(const IndicesArithmeticEncoder&) = delete;
  virtual ~IndicesArithmeticEncoder() = default;

  void encodeIndexIsNew(const bool indexIsNew)
  {
    _enc.encode(indexIsNew, _ctx.indexIsNewCtx);
  }

  void encodeIsInitCrease(const bool isInitCrease)
  {
    // Reuse indexIsNewCtx that is not used to code crease attributes.
    _enc.encode(isInitCrease, _ctx.indexIsNewCtx);
  }

  void encodeIndexDelta(
    const int32_t indexDelta,
    const int32_t ctxIndex = 0,
    const bool signedInt = true)
  {
    assert(ctxIndex >= 0 && ctxIndex < 3);
    encodeACExpGolombScalar(
      indexDelta, _ctx.indexCtxs[ctxIndex], 0, _enc, 0, signedInt);
  }

  void encodeIndexDelta(
    int32_t indexDelta,
    int32_t lastIndexDelta,
    const int32_t indexCounter,
    const int32_t ctxIndex = 0,
    const bool signedInt = true)
  {
    assert(ctxIndex >= 0 && ctxIndex < 3);
    const bool invert = 2 * lastIndexDelta >= indexCounter;

    if (invert) {
      indexDelta = indexCounter - 1 - indexDelta;
      lastIndexDelta = indexCounter - 1 - lastIndexDelta;
    }

    const int32_t codedDelta = indexDelta > 2 * lastIndexDelta
      ? (indexDelta & 1 ? -indexDelta : indexDelta) >> 1
      : indexDelta - lastIndexDelta;

    encodeACExpGolombScalar(
      codedDelta, _ctx.indexCtxs[ctxIndex], 0, _enc, 0, signedInt);
  }

  void encodePredictorIndex(
    const int32_t predIndex,
    const int32_t ctxIndex,
    const bool signedInt = true)
  {
    assert(ctxIndex >= 0 && ctxIndex < 3);
    encodeACExpGolombScalar(
      predIndex, _ctx.predictorIndexCtxs[ctxIndex], 0, _enc, 0, signedInt);
  }

  void encodeIndexIsSame(
    const bool attributeIndexIsSame, const int32_t ctxIndex)
  {
    assert(ctxIndex >= 0 && ctxIndex < 2 + _ctx.kNumSeamContexts);
    _enc.encode(attributeIndexIsSame, _ctx.indexIsSameCtx[ctxIndex]);
  }

  IndicesArithmeticCodingContext& ctx() { return _ctx; }

  virtual void dump(LogStream& log) const { _ctx.dump(log); }

protected:
  IndicesArithmeticCodingContext _ctx;
  ArithmeticEncoder& _enc;
};

}  // namespace pmc
