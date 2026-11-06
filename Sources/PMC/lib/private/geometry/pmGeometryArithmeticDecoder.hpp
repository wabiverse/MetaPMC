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

class GeometryArithmeticDecoder {
public:
  GeometryArithmeticDecoder() = default;
  GeometryArithmeticDecoder(const GeometryArithmeticDecoder&) = delete;
  GeometryArithmeticDecoder&
  operator=(const GeometryArithmeticDecoder&) = delete;
  ~GeometryArithmeticDecoder() = default;

  Error start(
    const ByteBuffer& inputBuffer,
    const GeometryContext& geomCtx,
    const GeometrySliceInfo& sliceInfo,
    const bool groupCtx,
    const bool flipSign);

  // Stop decoder and return number of bytes consumed relative to inputBuffer
  size_t stop(const ByteBuffer& inputBuffer);

  bool decodeAddFFan0(
    const int32_t ctxIndexPivotPriority,
    const int32_t ctxIndexFFanConfig)
  {
    return _dec.decode(_ctx.ffanAddCtxs0[ctxIndexPivotPriority][ctxIndexFFanConfig]);
  }

  bool decodeAddFFan1(const int32_t ctxIndexPivotPriority)
  {
    return _dec.decode(_ctx.ffanAddCtxs1[ctxIndexPivotPriority]);
  }

  int32_t decodeVertexLocalIndex(const int32_t ctxIndex)
  {
    int32_t vertexIndex = -1;
    decodeACExpGolombScalar(
      vertexIndex, _ctx.vertexLocalIndexCtxs[ctxIndex], 0, _dec);
    return vertexIndex;
  }

  bool decodeVertexIndexDirection()
  {
    return _dec.decode(_ctx.vertexIndexDirectionCtx);
  }

  int32_t decodeVertexIndexPredictorIndex()
  {
    return _dec.decode(_ctx.vertexIndexPredCtx);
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

  int32_t
  decodePredictorIndex(const int32_t ctxIndex, const int32_t shapeIndex)
  {
    assert(ctxIndex >= 0);
    assert(ctxIndex < GeometryArithmeticCodingContext::residualCtxCount);
    assert(shapeIndex >= 0 && shapeIndex < 8);
    auto* const ctxs = _ctx.predictorIndexCtxs[ctxIndex][shapeIndex];
    if (_dec.decode(ctxs[0])) {
      return 0;
    } else if (_dec.decode(ctxs[1])) {
      return 1;
    } else {
      return 2 + (!_dec.decode(ctxs[2]));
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

  Vec3<int32_t> decodeResidual(
    const int32_t ctxIndex,
    const bool* const outliers = nullptr)
  {
    assert(ctxIndex >= 0);
    assert(ctxIndex < GeometryArithmeticCodingContext::residualCtxCount);
    Vec3<int32_t> residual;
    int32_t numZeros = 0;
    for (int32_t k = 0; k < 3; ++k) {
      auto& value = residual[k];
      const auto resCtxIdx = _ctx.getResidualCtxIndex(residual, k, ctxIndex);
      auto& ctx = _ctx.residualCtxs[resCtxIdx];
      const auto c = (outliers && outliers[k]) ? 3 : k;
      decodeACExpGolombScalar(
        value, ctx, c, _dec, _ctx.flipSign[k], true, numZeros);
      _ctx.residueGroup[k] = getResidualGroup(value);
      if (_ctx.isFlipSign && value) {
        _ctx.flipSign[k] = value < 0;
      }
      numZeros += value == 0;
    }
    return residual;
  }

  bool decodePredictionRefinementMode() 
  {
    return _dec.decode(_ctx.predictionRefinementModeCtx);
  }

  Vec3<int32_t> decodeResidualOfRotationRefinement(
    const Vec3<int32_t>& prediction,
    const Vec3<int32_t>& prevResidual,
    const int32_t ctxIndex)
  {
    assert(ctxIndex >= 0);
    assert(ctxIndex < GeometryArithmeticCodingContext::residualCtxCount);
    Vec3<int32_t> residual;
    int32_t numZeros = 0;
    for (int32_t k = 0; k < 3; ++k) {
      auto& value = residual[k];
      auto& flipSignIdx = _ctx.flipSign[k];
      const auto resCtxIdx = _ctx.getResidualCtxIndex(residual, k, ctxIndex);
      auto& ctx = _ctx.residualCtxs[resCtxIdx];
      if (k < 2) {
        decodeACExpGolombScalar(
          value, ctx, k, _dec, flipSignIdx, true, numZeros);
      } else {
        const Vec2<int32_t> residual2{residual[0], residual[1]};
        const auto squaredPred = std::max(
          uint64_t(0), 
          norm2<uint64_t>(prevResidual) - norm2<uint64_t>(residual2));
        int32_t res;
        decodeACExpGolombScalar(
          res, ctx, k, _dec, flipSignIdx, true, numZeros);
        value = res + int32_t(approximateSqrt(squaredPred));
        if(_dec.decode(_ctx.rotationRefinementSignCtx))
          value = -value;
      }
      _ctx.residueGroup[k] = getResidualGroup(value);
      if (_ctx.isFlipSign && value) {
        flipSignIdx = value < 0;
      }
      numZeros += value == 0;
    }
    return residual;
  }

  Vec3<int32_t> decodePosition(const Vec3<int32_t>& range)
  {
    Vec3<int32_t> position;
    for (int32_t k = 0; k < 3; ++k) {
      int32_t symbol = 0;
      const auto numBits = range[k];
      for (int32_t i = 0; i < numBits; ++i) {
        symbol += _dec.decode() << (numBits - 1 - i);
      }
      assert(symbol >= 0 && symbol < (1 << numBits));
      position[k] = symbol;
    }
    return position;
  }

  bool decodeIsNewPosition() { return _dec.decode(_ctx.isNewPositionCtx); }

  int32_t decodeOldPositionDeltaIndex()
  {
    int32_t indexDelta;
    decodeACExpGolombScalar(
      indexDelta, _ctx.oldPositionDeltaIndexCtx, 0, _dec);
    return indexDelta;
  }

  int32_t decodeTFanConfig(const int32_t ctxIndex)
  {
    auto& ctxs = _ctx.configCtxs[ctxIndex];
    return decodeACGR(9, ctxs, _dec);
  }

  int32_t
  decodeFFanSize(const int32_t runningDegree, const int32_t ctxIndexBase)
  {
    const int32_t l = std::max(7 - std::abs(runningDegree), 0);
    int32_t s = 1;
    if (l > 0) {
      s += decodeACGR(l + 1, &_ctx.ffanSizeCtxs[ctxIndexBase], _dec);
    }
    if (s == l + 1) {
      s += _dec.decodeExpGolomb(0, &_ctx.ffanSizeExpGolombCtx, 1);
    }
    return s;
  }

  bool decodeIsQuadFace()
  {
    return _dec.decode(_ctx.faceDegreeCtxs.isZeroCtx[0]);
  }

  bool decodeRegularizedEdge(const int32_t ctxIndex)
  {
    return _dec.decode(_ctx.regularizedEdgeCtxs[ctxIndex]);
  }

  int32_t decodeFaceDegree()
  {
    int32_t degree = 0;
    decodeACExpGolombScalar(degree, _ctx.faceDegreeCtxs, 0, _dec, 0, false);

    return degree + 3;
  }

  bool decodeAllRemainingVerticesNew(int i)
  {
    return _dec.decode(_ctx.remainingVerticesStateCtx[i]);
  }

  bool decodeIsVertexNew() { return _dec.decode(_ctx.vertexStateCtx); }

  void dump(LogStream& log) const { _ctx.dump(log); }

private:
  GeometryArithmeticCodingContext _ctx;
  ArithmeticDecoder _dec;
};

}  // namespace pmc
