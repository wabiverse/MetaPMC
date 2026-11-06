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

#include <lib/private/attribute/pmAttributeArithmeticCodingContext.hpp>
#include <lib/private/shared/pmIndicesArithmeticDecoder.hpp>
#include <lib/private/pmArithmeticCodec.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class AttributeArithmeticDecoder {
public:
  AttributeArithmeticDecoder() : _indicesDecoder(_dec) {}
  AttributeArithmeticDecoder(const AttributeArithmeticDecoder&) = delete;
  AttributeArithmeticDecoder&
  operator=(const AttributeArithmeticDecoder&) = delete;
  ~AttributeArithmeticDecoder() = default;

  Error start(
    const int32_t dim,
    const ByteBuffer& inputBuffer,
    const bool hasOutlierResidualComponent,
    const int32_t restrictedOutlierResidualComponent);

  Error startSubVec(const int32_t firstComponent, const int32_t numComponents)
  {
    if (firstComponent == 0) {
      _subDim = std::min(_dim, numComponents);
    } else {
      // if coding multiple subVecs then cannot be in mode where the number of coded dimensions is smaller than the input dimensions
      assert(firstComponent + numComponents <= _dim);
      _subDim = numComponents;
    }
    return _ctx.init(_subDim, firstComponent);
  }

  GVec decodeSinglewayPredictionWeights()
  {
    GVec spredWeightsRes;
    for (int32_t i = 0; i < 2; ++i) {
      decodeACExpGolombScalar(
        spredWeightsRes[i], _ctx.singlewayPredictionWeightsCtx, 0, _dec);
    }
    return spredWeightsRes;
  }

  GVec decodeMultiwayPredictionWeights()
  {
    GVec mpredWeightsRes;
    for (int32_t i = 0; i < 2; ++i) {
      decodeACExpGolombScalar(
        mpredWeightsRes[i], _ctx.multiwayPredictionWeightsCtx, 0, _dec);
    }
    return mpredWeightsRes;
  }

  int32_t decodePredictorIndex(const int32_t ctxIndex)
  {
    assert(ctxIndex >= 0 && ctxIndex < 8);
    auto* const ctxs = _ctx.predictorIndexCtxs[ctxIndex];
    if (_dec.decode(ctxs[0])) {
      return 0;
    } else if (_dec.decode(ctxs[1])) {
      return 1;
    } else {
      return 2 + (!_dec.decode(ctxs[2]));
    }
  }

  void decodeResidual(
    ASubVec& residual,
    const int32_t ctxIndex,
    const bool* const outliers = nullptr)
  {
    assert(ctxIndex >= 0 && ctxIndex < 8);
    decodeACExpGolombVec(
      residual.data(), _subDim, _ctx.residualCtxs[ctxIndex], _dec, true,
      outliers);
  }

  bool decodeOrientation() { return _dec.decode(); }

  void decodeAttribute(ASubVec& attribute, const int32_t* const range)
  {
    assert(range != nullptr);
    for (int32_t k = 0; k < _subDim; ++k) {
      const auto numBits = range[k];
      assert(numBits <= MaxAttributeMeshpartRangeLog2);
      auto* ctxs =
        _ctx.residualFLCtxs.data() + k * MaxAttributeMeshpartRangeLog2;
      int32_t symbol = 0;
      for (int32_t i = 0; i < numBits; ++i) {
        symbol += _dec.decode(ctxs[i]) << (numBits - 1 - i);
      }
      assert(symbol >= 0 && symbol < (1 << numBits));
      attribute[k] = symbol;
    }
  }

  IndicesArithmeticDecoder& indicesDecoder() { return _indicesDecoder; }

  void dump(LogStream& log) const { _ctx.dump(log); }

  int32_t totalCodedComponents() const { return _dim; }
  int32_t codedComponents() const { return _subDim; }

private:
  AttributeArithmeticCodingContext _ctx;
  ArithmeticDecoder _dec;
  IndicesArithmeticDecoder _indicesDecoder;
  int32_t _dim;
  int32_t _subDim;
};

}  // namespace pmc
