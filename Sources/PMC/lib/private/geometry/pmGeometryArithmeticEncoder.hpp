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

#include <lib/private/geometry/pmGeometryArithmeticCodingContext.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class GeometryArithmeticEncoder {
public:
  GeometryArithmeticEncoder() = default;
  GeometryArithmeticEncoder(const GeometryArithmeticEncoder&) = delete;
  GeometryArithmeticEncoder&
  operator=(const GeometryArithmeticEncoder&) = delete;
  ~GeometryArithmeticEncoder() = default;

  Error start(
    const ByteBuffer& outputBuffer,
    const GeometryContext& geomCtx,
    const GeometrySliceInfo& sliceInfo,
    const bool groupCtx,
    const bool flipSign);

  Error stop(ByteBuffer& outputBuffer);

  void encodeAddFFan0(
    const bool addFFan0, 
    const int32_t ctxIndexPivotPriority,
    const int32_t ctxIndexFFanConfig)
  {
    _enc.encode(addFFan0, _ctx.ffanAddCtxs0[ctxIndexPivotPriority][ctxIndexFFanConfig]);
  }

  void encodeAddFFan1(
    const bool addFFan1, 
    const int32_t ctxIndexPivotPriority)
  {
    _enc.encode(addFFan1, _ctx.ffanAddCtxs1[ctxIndexPivotPriority]);
  }

  void encodeVertexIndexPredictorIndex(const int32_t predIndex)
  {
    assert(predIndex == 0 || predIndex == 1);
    _enc.encode(predIndex, _ctx.vertexIndexPredCtx);
  }

  int32_t estimateVertexIndexBits(
    const int32_t localIndex,
    const int32_t predIndex,
    const int32_t ctxIndex,
    const bool isPredVertexActive,
    const bool direction) const
  {
    assert(predIndex == 0 || predIndex == 1);
    auto bits = _ctx.vertexIndexPredCtx.estimateBits(predIndex);
    bits += estimateACExpGolombBitsVec(
      &localIndex, 1, _ctx.vertexLocalIndexCtxs[ctxIndex]);
    if (localIndex == 0 && !isPredVertexActive) {
      bits += _ctx.vertexIndexDirectionCtx.estimateBits(direction);
    }
    return bits;
  }

  void encodeVertexLocalIndex(const int32_t localIndex, const int32_t ctxIndex)
  {
    encodeACExpGolombScalar(
      localIndex, _ctx.vertexLocalIndexCtxs[ctxIndex], 0, _enc);
  }

  void encodeVertexIndexDirection(const bool direction)
  {
    _enc.encode(direction, _ctx.vertexIndexDirectionCtx);
  }

  void encodeTFanConfig(const int32_t config, const int32_t ctxIndex)
  {
    auto& ctxs = _ctx.configCtxs[ctxIndex];
    encodeACGR(9, config, ctxs, _enc);
  }

  void encodeFFanSize(
    const int32_t ffanSizeMinusOne,
    const int32_t runningDegree,
    const int32_t ctxIndexBase)
  {
    const int32_t l = std::max(7 - std::abs(runningDegree), 0);
    int32_t val = std::min(ffanSizeMinusOne, l);
    if (l > 0) {
      encodeACGR(l + 1, val, &_ctx.ffanSizeCtxs[ctxIndexBase], _enc);
    }
    if (val == l) {
      _enc.encodeExpGolomb(
        ffanSizeMinusOne - l, 0, &_ctx.ffanSizeExpGolombCtx, 1);
    }
  }

  void encodeIsQuadFace(const bool isTriangle)
  {
    _enc.encode(isTriangle, _ctx.faceDegreeCtxs.isZeroCtx[0]);
  }

  void encodeRegularizedEdge(const bool regularizedEdge, const int32_t ctxIndex)
  {
    _enc.encode(regularizedEdge, _ctx.regularizedEdgeCtxs[ctxIndex]);
  }

  void encodeFaceDegree(const int32_t faceDegree)
  {
    const int32_t faceDegreeMinus3 = faceDegree - 3;
    assert(faceDegreeMinus3 >= 0);
    encodeACExpGolombScalar(
      faceDegreeMinus3, _ctx.faceDegreeCtxs, 0, _enc, 0, false);
  }

  void encodeAllRemainingVerticesNew(const bool allNew, int i)
  {
    _enc.encode(allNew, _ctx.remainingVerticesStateCtx[i]);
  }

  void encodeIsVertexNew(const bool isNew)
  {
    _enc.encode(isNew, _ctx.vertexStateCtx);
  }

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
    const int32_t predIndex,
    const int32_t ctxIndex,
    const int32_t shapeIndex) const
  {
    assert(ctxIndex >= 0);
    assert(ctxIndex < GeometryArithmeticCodingContext::residualCtxCount);
    assert(predIndex >= 0 && predIndex < 4);
    assert(shapeIndex >= 0 && shapeIndex < 8);
    const auto* const ctxs = _ctx.predictorIndexCtxs[ctxIndex][shapeIndex];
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

  void encodePredictorIndex(
    const int32_t predIndex, const int32_t ctxIndex, const int32_t shapeIndex)
  {
    assert(ctxIndex >= 0);
    assert(ctxIndex < GeometryArithmeticCodingContext::residualCtxCount);
    assert(predIndex >= 0 && predIndex < 4);
    assert(shapeIndex >= 0 && shapeIndex < 8);
    auto* const ctxs = _ctx.predictorIndexCtxs[ctxIndex][shapeIndex];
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

  int32_t
  estimatePositionBits(const Vec3<int32_t>&, const Vec3<int32_t>& range) const
  {
    return (range[0] + range[1] + range[2]) << 10;
  }

  void
  encodePosition(const Vec3<int32_t>& position, const Vec3<int32_t>& range)
  {
    for (int32_t k = 0; k < 3; ++k) {
      const auto symbol = position[k];
      const auto numBits = range[k];
      assert(symbol >= 0 && symbol < (1 << numBits));
      for (int32_t i = 0; i < numBits; ++i) {
        _enc.encode((symbol >> (numBits - 1 - i)) & 1);
      }
    }
  }

  int32_t getResidualGroup(const int32_t residual) const
  {
    if (!_ctx.isGroupCtx) {
      return 0;
    }
    const int32_t absResidual = std::abs(residual);
    if (absResidual < _ctx.kLowGroupCtxThr) return 0;
    if (absResidual < _ctx.kHighGroupCtxThr) return 1;
    return 2;
  }

  int32_t estimateResidualBits(
    const Vec3<int32_t>& residual,
    const int32_t ctxIndex,
    const bool* const outliers) const
  {
    assert(ctxIndex >= 0);
    assert(ctxIndex < GeometryArithmeticCodingContext::residualCtxCount);
    int32_t bits = 0;
    int32_t numZeros = 0;
    for (int32_t k = 0; k < 3; ++k) {
      const auto c = outliers[k] ? 3 : k;
      const auto resCtxIdx = _ctx.getResidualCtxIndex(residual, k, ctxIndex);
      const auto& ctx = _ctx.residualCtxs[resCtxIdx];
      bits += estimateACExpGolombBitsScalar(
        residual[k], ctx, c, _ctx.flipSign[k], true, numZeros);
      numZeros += residual[k] == 0;
    }
    return bits;
  }

  void encodeResidual(
    const Vec3<int32_t>& residual,
    const int32_t ctxIndex,
    const bool* const outliers = nullptr)
  {
    assert(ctxIndex >= 0);
    assert(ctxIndex < GeometryArithmeticCodingContext::residualCtxCount);
    assert(residual.data() != nullptr);
    int32_t numZeros = 0;
    for (int32_t k = 0; k < 3; ++k) {
      const auto value = residual[k];
      const auto resCtxIdx = _ctx.getResidualCtxIndex(residual, k, ctxIndex);
      auto& ctx = _ctx.residualCtxs[resCtxIdx];
      const auto c = (outliers && outliers[k]) ? 3 : k;
      encodeACExpGolombScalar(
        value, ctx, c, _enc, _ctx.flipSign[k], true, numZeros);
      _ctx.residueGroup[k] = getResidualGroup(value);
      if (_ctx.isFlipSign && value) {
        _ctx.flipSign[k] = value < 0;
      }
      numZeros += value == 0;
    }
  }

  int32_t estimateOldPositionDeltaIndexBits(const int32_t indexDelta) const
  {
    return estimateACExpGolombBitsVec(
      &indexDelta, 1, _ctx.oldPositionDeltaIndexCtx);
  }

  int32_t estimateIsNewPosition(const bool isNewPosition)
  {
    return _ctx.isNewPositionCtx.estimateBits(isNewPosition);
  }

  void encodeIsNewPosition(const bool isNewPosition)
  {
    _enc.encode(isNewPosition, _ctx.isNewPositionCtx);
  }

  void encodeOldPositionDeltaIndex(const int32_t indexDelta)
  {
    encodeACExpGolombScalar(
      indexDelta, _ctx.oldPositionDeltaIndexCtx, 0, _enc);
  }

  void encodePredictionRefinementMode(const bool mode) {
    _enc.encode(mode, _ctx.predictionRefinementModeCtx);
  }

  void encodeResidualOfRotationRefinement(
    const Vec3<int32_t>& prediction,
    const Vec3<int32_t>& residual,
    const Vec3<int32_t>& prevResidual,
    const int32_t ctxIndex)
  {
    assert(ctxIndex >= 0);
    assert(residual.data() != nullptr);
    int32_t numZeros = 0;
    for (int32_t k = 0; k < 3; ++k) {
      const auto value = residual[k];
      auto& flipSignIdx = _ctx.flipSign[k];
      const auto resCtxIdx = _ctx.getResidualCtxIndex(residual, k, ctxIndex);
      auto& ctx = _ctx.residualCtxs[resCtxIdx];
      if (k < 2) {
        // Encode the first two ordered components as they are.
        encodeACExpGolombScalar(
          value, ctx, k, _enc, flipSignIdx, true, numZeros);
      } else {
        // Use property of rotated residual vectors to predict the third
        // ordered component, then encode the residual and the sign
        const Vec2<int32_t> residual2{residual[0], residual[1]};
        const auto squaredPred = std::max(
          uint64_t(0), 
          norm2<uint64_t>(prevResidual) - norm2<uint64_t>(residual2));
        const int32_t pred = approximateSqrt(squaredPred);
        encodeACExpGolombScalar(
          std::abs(value) - pred, ctx, k, _enc, flipSignIdx, true, numZeros);
        _enc.encode(value < 0, _ctx.rotationRefinementSignCtx);
      }
      _ctx.residueGroup[k] = getResidualGroup(value);
      if (_ctx.isFlipSign && value) {
        flipSignIdx = value < 0;
      }
      numZeros += value == 0;
    }
  }

  void dump(LogStream& log) const { _ctx.dump(log); }

private:
  GeometryArithmeticCodingContext _ctx;
  ArithmeticEncoder _enc;
};

}  // namespace pmc
