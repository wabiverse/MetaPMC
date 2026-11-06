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
#include <lib/private/shared/pmIndicesArithmeticEncoder.hpp>
#include <lib/private/pmArithmeticCodec.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class AttributeArithmeticEncoder {
public:
  explicit AttributeArithmeticEncoder() : _indicesEncoder(_enc) {}
  AttributeArithmeticEncoder(const AttributeArithmeticEncoder&) = delete;
  AttributeArithmeticEncoder&
  operator=(const AttributeArithmeticEncoder&) = delete;
  virtual ~AttributeArithmeticEncoder() = default;

  virtual Error start(
    const int32_t totalNumCodedComponents,
    ByteBuffer& outputBuffer,
    const bool hasOutlierResidualComponent,
    const int32_t restrictedOutlierResidualComponent);

  virtual Error
  startSubVec(const int32_t firstComponent, const int32_t numComponents)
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

  virtual Error stop(ByteBuffer& outputBuffer);

  void
  encodeSinglewayPredictionWeights(const GVec& spredWeightsRes)
  {
    for (int32_t i = 0; i < 2; ++i) {
      encodeACExpGolombScalar(
        spredWeightsRes[i], _ctx.singlewayPredictionWeightsCtx, 0, _enc);
    }
  }

  void
  encodeMultiwayPredictionWeights(const GVec& mpredWeightsRes)
  {
    for (int32_t i = 0; i < 2; ++i) {
      encodeACExpGolombScalar(
        mpredWeightsRes[i], _ctx.multiwayPredictionWeightsCtx, 0, _enc);
    }
  }

  int32_t estimatePredictorIndexBits(
    const int32_t predIndex, const int32_t ctxIndex) const
  {
    assert(ctxIndex >= 0 && ctxIndex < 8);
    assert(predIndex >= 0 && predIndex < 4);
    const auto* const ctxs = _ctx.predictorIndexCtxs[ctxIndex];
    if (predIndex == 0) {
      return ctxs[0].estimateBits(true);
    }
    auto bits = ctxs[0].estimateBits(false);
    if (predIndex == 1) {
      bits += ctxs[1].estimateBits(true);
      return bits;
    }
    bits += ctxs[1].estimateBits(false) + ctxs[2].estimateBits(predIndex == 2);
    return bits;
  }

  void encodePredictorIndex(const int32_t predIndex, const int32_t ctxIndex)
  {
    assert(ctxIndex >= 0 && ctxIndex < 8);
    assert(predIndex >= 0 && predIndex < 4);
    auto* const ctxs = _ctx.predictorIndexCtxs[ctxIndex];
    if (predIndex == 0) {
      _enc.encode(true, ctxs[0]);
      return;
    }
    _enc.encode(false, ctxs[0]);
    if (predIndex == 1) {
      _enc.encode(true, ctxs[1]);
      return;
    }
    _enc.encode(false, ctxs[1]);
    _enc.encode(predIndex == 2, ctxs[2]);
  }

  int32_t estimateResidualBits(
    const ASubVec& residual,
    const int32_t ctxIndex,
    const bool* const outliers = nullptr) const
  {
    assert(ctxIndex >= 0 && ctxIndex < 8);

    return estimateACExpGolombBitsVec(
      residual.data(), _subDim, _ctx.residualCtxs[ctxIndex], true, outliers);
  }

  void encodeResidual(
    const ASubVec& residual,
    const int32_t ctxIndex,
    const bool* const outliers = nullptr)
  {
    assert(ctxIndex >= 0 && ctxIndex < 8);
    encodeACExpGolombVec(
      residual.data(), _subDim, _ctx.residualCtxs[ctxIndex], _enc, true,
      outliers);
  }

  int32_t estimateAttributeBits(
    const int32_t* const attribute, const int32_t* const range) const
  {
    assert(range != nullptr);
    assert(
      _ctx.residualFLCtxs.size() >= MaxAttributeMeshpartRangeLog2 * _subDim);
    int32_t bits = 0;
    for (int32_t k = 0; k < _subDim; ++k) {
      const auto numBits = range[k];
      assert(numBits <= MaxAttributeMeshpartRangeLog2);
      const auto* ctxs =
        _ctx.residualFLCtxs.data() + k * MaxAttributeMeshpartRangeLog2;
      const auto symbol = attribute[k];
      for (int32_t i = 0; i < numBits; ++i) {
        bits += ctxs[i].estimateBits((symbol >> (numBits - 1 - i)) & 1);
      }
    }
    return bits;
  }

  void
  encodeAttribute(const int32_t* const attribute, const int32_t* const range)
  {
    assert(attribute != nullptr);
    assert(range != nullptr);
    for (int32_t k = 0; k < _subDim; ++k) {
      const auto symbol = attribute[k];
      const auto numBits = range[k];
      assert(numBits <= MaxAttributeMeshpartRangeLog2);
      assert(symbol >= 0 && symbol < (1 << numBits));
      auto* ctxs =
        _ctx.residualFLCtxs.data() + k * MaxAttributeMeshpartRangeLog2;
      for (int32_t i = 0; i < numBits; ++i) {
        _enc.encode((symbol >> (numBits - 1 - i)) & 1, ctxs[i]);
      }
    }
  }

  IndicesArithmeticEncoder& indicesEncoder() { return _indicesEncoder; }

  virtual void dump(LogStream& log) const { _ctx.dump(log); }

  int32_t totalCodedComponents() const { return _dim; }
  int32_t codedComponents() const { return _subDim; }

protected:
  AttributeArithmeticCodingContext _ctx;
  ArithmeticEncoder _enc;
  IndicesArithmeticEncoder _indicesEncoder;
  int32_t _dim;     // total number of components to code
  int32_t _subDim;  // number of components to code in SubVec
};

}  // namespace pmc
