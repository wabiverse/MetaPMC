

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

#include <lib/private/attribute/pmCornerVertexAttributePredictor.hpp>

namespace pmc {

void 
CornerVertexAttributeLinearPredictor::reflect(
  const int32_t* const a, 
  const int32_t* const b, 
  const int32_t* const c,
  const int32_t dim, 
  int32_t* const pred) const 
{
  int64_t dp = 0;
  for (int32_t i = 0; i < dim; ++i) {
    dp += (b[i] - a[i]) * (2 * c[i] - a[i] - b[i]);
  }
  for (int32_t i = 0; i < dim; ++i) {
    pred[i] = 2 * (dp < 0 ? a[i] : b[i]) - c[i];
  }
}

void
CornerVertexAttributeLinearPredictor::computeAttributeSums(
  const AttributePredictionInfo& pinfo,
  ASubVec& a01,
  ASubVec& b01,
  ASubVec& c01) const
{
  const auto& neighbs = pinfo.neighbs;
  const auto& ap0 = neighbs[0].apred;
  const auto& ap1 = neighbs[1].apred;
  assert(ap1[0] >= 0 && ap1[1] >= 0 && ap1[2] >= 0);
  assert(ap0[0] >= 0 && ap0[1] >= 0 && ap0[2] >= 0);
  const auto a0 = getAttribute(ap0[0]);
  const auto b0 = getAttribute(ap0[1]);
  const auto c0 = getAttribute(ap0[2]);
  const auto a1 = getAttribute(ap1[0]);
  const auto b1 = getAttribute(ap1[1]);
  const auto c1 = getAttribute(ap1[2]);
  const auto dim = activeComponentsPerVector();

  if (ap0[0] == ap1[1]) {
    // ap0[0]/ap1[1] is the pivot
    for (int32_t i = 0; i < dim; ++i) {
      a01[i] = a0[i] + b1[i];
      b01[i] = b0[i] + a1[i];
      c01[i] = c0[i] + c1[i];
    }
  } else if (ap0[1] == ap1[0]) {
    // ap0[1]/ap1[0] is the pivot
    for (int32_t i = 0; i < dim; ++i) {
      a01[i] = b0[i] + a1[i];
      b01[i] = a0[i] + b1[i];
      c01[i] = c0[i] + c1[i];
    }
  } else {
    for (int32_t i = 0; i < dim; ++i) {
      a01[i] = a0[i] + a1[i];
      b01[i] = b0[i] + b1[i];
      c01[i] = c0[i] + c1[i];
    }
  }
}

void
CornerVertexAttributeLinearPredictor::updateMultiwayPredictionCosts(
  const int32_t attrIndex)
{
  if (_mpredInfo.updatePeriod == 0) {
    return;
  }
  const auto dim = activeComponentsPerVector();
  const int32_t* const attr = _attrCtx.attribute(attrIndex);
  AttributePredictionInfo pinfo;
  _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  ASubVec a01, b01, c01;
  computeAttributeSums(pinfo, a01, b01, c01);
  constexpr int32_t steps[3] = {0, 1, -1};
  for (int32_t i = 0; i < 3; ++i) {
    const auto wa = _mpredRunningWeights[0] + steps[i];
    for (int32_t j = 0; j < 3; ++j) {
      const auto wb = _mpredRunningWeights[1] + steps[j];
      const auto wc = 16 - wa - wb;
      AVec pred;
      int64_t cost = 0;
      for (int32_t k = 0; k < dim; ++k) {
        pred[k] = divExp2RoundHalfInf(wa * a01[k] + wb * b01[k] + wc * c01[k], 5);
        cost += std::abs(attr[_firstDim + k] - pred[k]);
      } 
      const auto mode = i * 3 + j;
      _mpredCosts[mode] += cost;
    }
  }
  _mpredCounter++;
  if (_mpredCounter == _mpredInfo.runningWeightsUpdatePeriod) {
    _mpredCounter = 0;
    int32_t pos;
    pos = int32_t(std::distance(
      _mpredCosts, std::min_element(_mpredCosts, _mpredCosts + 9)));
    const int32_t i = pos / 3;
    const int32_t j = pos % 3;
    const auto wa = _mpredRunningWeights[0] + steps[i];
    const auto wb = _mpredRunningWeights[1] + steps[j];
    _mpredRunningWeights = {wa, wb, 16 - wa - wb};
    std::fill(_mpredCosts, _mpredCosts + 9, 0);
  }
}

void
CornerVertexAttributeLinearPredictor::updateSinglewayPredictionCosts(
  const int32_t attrIndex)
{
  if (_spredInfo.updatePeriod == 0) {
    return;
  }
  const auto dim = activeComponentsPerVector();
  const int32_t* const attr = _attrCtx.attribute(attrIndex);
  AttributePredictionInfo pinfo;
  _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  const auto& ap0 = pinfo.neighbs[0].apred;
  assert(ap0[0] >= 0 && ap0[1] >= 0 && ap0[2] >= 0);
  const auto a0 = getAttribute(ap0[0]);
  const auto b0 = getAttribute(ap0[1]);
  const auto c0 = getAttribute(ap0[2]);

  constexpr int32_t steps[3] = {0, 1, -1};
  for (int32_t i = 0; i < 3; ++i) {
    const auto wa = _spredRunningWeights[0] + steps[i];
    for (int32_t j = 0; j < 3; ++j) {
      const auto wb = _spredRunningWeights[1] + steps[j];
      const auto wc = 32 - wa - wb;
      AVec pred;
      int64_t cost = 0;
      for (int32_t k = 0; k < dim; ++k) {
        pred[k] = divExp2RoundHalfInf(wa * a0[k] + wb * b0[k] + wc * c0[k], 5);
        cost += std::abs(attr[_firstDim + k] - pred[k]);
      } 
      const auto mode = i * 3 + j;
      _spredCosts[mode] += cost;
    }
  }
  _spredCounter++;
  if (_spredCounter == _spredInfo.runningWeightsUpdatePeriod) {
    _spredCounter = 0;
    int32_t pos;
    pos = int32_t(std::distance(
      _spredCosts, std::min_element(_spredCosts, _spredCosts + 9)));
    const int32_t i = pos / 3;
    const int32_t j = pos % 3;
    const auto wa = _spredRunningWeights[0] + steps[i];
    const auto wb = _spredRunningWeights[1] + steps[j];
    _spredRunningWeights = {wa, wb, 32 - wa - wb};
    std::fill(_spredCosts, _spredCosts + 9, 0);
  }
}

PredictionConfig
CornerVertexAttributeLinearPredictor::computePredictors(
  const int32_t attrIndex, AttributePredictorSet& predSet) const
{
  const auto dim = activeComponentsPerVector();
  AttributePredictionInfo pinfo;
  predSet.predInfo = _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  const auto& neighbs = pinfo.neighbs;
  const auto& ap0 = neighbs[0].apred;
  const auto& ap1 = neighbs[1].apred;
  if (ap1[2] >= 0) {
    assert(ap1[0] >= 0 && ap1[1] >= 0);
    assert(ap0[0] >= 0 && ap0[1] >= 0 && ap0[2] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    const auto c0 = getAttribute(ap0[2]);
    const auto a1 = getAttribute(ap1[0]);
    const auto b1 = getAttribute(ap1[1]);
    const auto c1 = getAttribute(ap1[2]);
    ASubVec a01, b01, c01;
    computeAttributeSums(pinfo, a01, b01, c01);
    // Put within parallelogram prediction at the front
    constexpr int32_t predOrderCandicate[2][4] = {{0, 1, 2, 3}, {2, 3, 1, 0}};
    const auto& predOrder = predOrderCandicate[bool(predSet.predInfo)];
    ASubVec pred0, pred1, pred2, pred3;

    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = divExp2RoundHalfInf(_mpredWeights[0] * a01[i] + 
                                     _mpredWeights[1] * b01[i] + 
                                     _mpredWeights[2] * c01[i], 5);
      pred1[i] = divExp2RoundHalfInf(2 * b01[i] - a01[i], 1);
      pred2[i] = a1[i] + b1[i] - c1[i];
      pred3[i] = a0[i] + b0[i] - c0[i];
    }
    predSet.preds[predOrder[0]] = pred0;
    predSet.preds[predOrder[1]] = pred1;
    predSet.preds[predOrder[2]] = pred2;
    predSet.preds[predOrder[3]] = pred3;
    predSet.count = 4;
    predSet.isAccurate = true;
    return PredictionConfig::SIX_NEIGHBORS;
  } else if (ap0[2] >= 0) {
    assert(ap0[0] >= 0 && ap0[1] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    const auto c0 = getAttribute(ap0[2]);
    // Put within parallelogram prediction at the front
    constexpr int32_t predOrderCandicate[2][4] = {{0, 1, 2, 3}, {1, 0, 2, 3}};
    const auto& predOrder = predOrderCandicate[bool(predSet.predInfo)];
    ASubVec pred0, pred1, pred2, pred3;

    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = divExp2RoundHalfInf(_spredWeights[0] * a0[i] + 
                                     _spredWeights[1] * b0[i] + 
                                     _spredWeights[2] * c0[i], 5);
      pred1[i] = a0[i] + b0[i] - c0[i];
      pred2[i] = b0[i];
    }
    reflect(a0, b0, c0, dim, pred3.data());
    predSet.preds[predOrder[0]] = pred0;
    predSet.preds[predOrder[1]] = pred1;
    predSet.preds[predOrder[2]] = pred2;
    predSet.preds[predOrder[3]] = pred3;
    predSet.count = 4;
    predSet.isAccurate = true;
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (ap0[1] >= 0) {
    assert(ap0[0] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    ASubVec pred0;
    if (_attrCtx.meshFaceType() == MeshFaceType::TRIANGULAR) {
      for (int32_t i = 0; i < dim; ++i) {
        pred0[i] = divExp2RoundHalfInf(a0[i] + b0[i], 1);
      }
      predSet.preds[0] = pred0;
      predSet.count = 1;
    } else {
      ASubVec pred1;
      for (int32_t i = 0; i < dim; ++i) {
        pred0[i] = b0[i];
        pred1[i] = a0[i];
      }
      predSet.preds[0] = pred0;
      predSet.preds[1] = pred1;
      predSet.count = 2;
    }
    return PredictionConfig::TWO_NEIGHBORS;
  } else if (ap0[0] >= 0) {
    const auto a0 = getAttribute(ap0[0]);
    ASubVec pred0;
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = a0[i];
    }
    predSet.preds[0] = pred0;
    predSet.count = 1;
    return PredictionConfig::ONE_NEIGHBORS;
  } else {
    predSet.count = 1;
    predSet.preds[0] = std::nullopt;
    const int32_t selection[] = {0, 3, 7};
    for (const auto k : selection) {
      const auto pindex = _cachePreds.get(k);
      if (pindex == -1) {
        break;
      }
      ASubVec pred;
      const auto attr = getAttribute(pindex);
      for (int32_t i = 0; i < dim; ++i) {
        pred[i] = attr[i];
      }
      predSet.preds[predSet.count++] = pred;
    }
    return PredictionConfig::ZERO_NEIGHBORS;
  }
}

PredictionConfig
CornerVertexAttributeGeometryGuidedPredictor::computePredictors(
  const int32_t attrIndex, AttributePredictorSet& predSet) const
{
  const auto dim = activeComponentsPerVector();
  const bool texCoordPredEnabled = (_attrCtx.componentsPerVector() == 2)
    && _attrCtx.attributeMeshpartInfo().useTexCoordinatesPredictors;

  AttributePredictionInfo pinfo;
  predSet.predInfo = _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  const auto& neighbs = pinfo.neighbs;
  const auto& ap0 = neighbs[0].apred;
  const auto& ap1 = neighbs[1].apred;
  if (ap1[2] >= 0) {
    assert(ap1[0] >= 0 && ap1[1] >= 0);
    assert(ap0[0] >= 0 && ap0[1] >= 0 && ap0[2] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    const auto c0 = getAttribute(ap0[2]);
    const auto a1 = getAttribute(ap1[0]);
    const auto b1 = getAttribute(ap1[1]);
    const auto c1 = getAttribute(ap1[2]);
    ASubVec a01, b01, c01;
    computeAttributeSums(pinfo, a01, b01, c01);
    // Put within parallelogram prediction at the front
    constexpr int32_t predOrderCandicate[2][4] = {{0, 1, 2, 3}, {1, 2, 3, 0}};
    const auto& predOrder = predOrderCandicate[bool(predSet.predInfo)];
    ASubVec pred0(0), pred1(0), pred2(0), pred3(0);

    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = divExp2RoundHalfInf(_mpredWeights[0] * a01[i] + 
                                     _mpredWeights[1] * b01[i] + 
                                     _mpredWeights[2] * c01[i], 5);
    }

    const auto& gp0 = neighbs[0].gpred;
    const auto& gp1 = neighbs[1].gpred;
    const auto A0 = _attrCtx.position(gp0[0]);
    const auto B0 = _attrCtx.position(gp0[1]);
    const auto C0 = _attrCtx.position(gp0[2]);
    const auto D0 = _attrCtx.position(neighbs[0].gindex);
    const auto A1 = _attrCtx.position(gp1[0]);
    const auto B1 = _attrCtx.position(gp1[1]);
    const auto C1 = _attrCtx.position(gp1[2]);
    const auto D1 = _attrCtx.position(neighbs[1].gindex);

    ASubVec genParaPred0, genParaPred1;
    computeGeneralizedParallelogramPrediction(
      a0, b0, c0, dim, A0, B0, C0, D0, genParaPred0.data());
    computeGeneralizedParallelogramPrediction(
      a1, b1, c1, dim, A1, B1, C1, D1, genParaPred1.data());

    for (int32_t i = 0; i < dim; ++i) {
      pred1[i] = divExp2RoundHalfInf(genParaPred0[i] + genParaPred1[i], 1);
    }

    if (texCoordPredEnabled) {
      for (int32_t i = 0; i < dim; ++i) {
        pred2[i] = divExp2RoundHalfInf(2 * b01[i] - a01[i], 1);
      }

      if (predSet.predInfo) {
        // within parallelogram prediction
        for (int32_t i = 0; i < dim; ++i) {
          pred3[i] = a0[i] + b0[i] - c0[i];
        }

        if (predSet.predInfo == 2) {
          // two within parallelogram predictions
          for (int32_t i = 0; i < dim; ++i) {
            pred3[i] += a1[i] + b1[i] - c1[i];
            pred3[i] = divExp2RoundHalfInf(pred3[i], 1);
          }
        }
      } else {
        ASubVec genTexPred0, genTexPred1;
        computeTexCoordinatesPrediction(
          a0, b0, c0, A0, B0, D0, genTexPred0.data());
        computeTexCoordinatesPrediction(
          a1, b1, c1, A1, B1, D1, genTexPred1.data());
        for (int32_t i = 0; i < dim; ++i) {
          pred3[i] = divExp2RoundHalfInf(genTexPred0[i] + genTexPred1[i], 1);
        }
      }
    } else {
      for (int32_t i = 0; i < dim; ++i) {
        pred2[i] = a1[i] + b1[i] - c1[i];
        pred3[i] = a0[i] + b0[i] - c0[i];
      }
    }
    predSet.count = 4;
    predSet.preds[predOrder[0]] = pred0;
    predSet.preds[predOrder[1]] = pred1;
    predSet.preds[predOrder[2]] = pred2;
    predSet.preds[predOrder[3]] = pred3;
    predSet.isAccurate = true;
    collapsePredictors({{0, 1}}, predSet);
    return PredictionConfig::SIX_NEIGHBORS;
  } else if (ap0[2] >= 0) {
    assert(ap0[0] >= 0 && ap0[1] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    const auto c0 = getAttribute(ap0[2]);
    // Put within parallelogram prediction at the front
    constexpr int32_t predOrderCandicate[2][4] = {{0, 1, 2, 3}, {1, 2, 3, 0}};
    const auto& predOrder = predOrderCandicate[bool(predSet.predInfo)];
    ASubVec pred0(0), pred1(0), pred2(0), pred3(0);

    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = divExp2RoundHalfInf(_spredWeights[0] * a0[i] +
                                     _spredWeights[1] * b0[i] +
                                     _spredWeights[2] * c0[i], 5);
    }
    const auto& gp0 = neighbs[0].gpred;
    const auto A0 = _attrCtx.position(gp0[0]);
    const auto B0 = _attrCtx.position(gp0[1]);
    const auto C0 = _attrCtx.position(gp0[2]);
    const auto D0 = _attrCtx.position(neighbs[0].gindex);
    computeGeneralizedParallelogramPrediction(
      a0, b0, c0, dim, A0, B0, C0, D0, pred1.data());
    if (texCoordPredEnabled) {
      computeTexCoordinatesPrediction(a0, b0, c0, A0, B0, D0, pred2.data());
      for (int32_t i = 0; i < dim; ++i) {
        pred3[i] = a0[i] + b0[i] - c0[i];
      }
    } else {
      for (int32_t i = 0; i < dim; ++i) {
        pred2[i] = a0[i] + b0[i] - c0[i];
        pred3[i] = b0[i];
      }
    }
    predSet.count = 4;
    predSet.preds[predOrder[0]] = pred0;
    predSet.preds[predOrder[1]] = pred1;
    predSet.preds[predOrder[2]] = pred2;
    predSet.preds[predOrder[3]] = pred3;
    collapsePredictors({{0, 1}, {1, 2}, {2, 3}}, predSet);
    predSet.isAccurate = true;
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (ap0[1] >= 0) {
    assert(ap0[0] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    ASubVec pred0(0);
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = divExp2RoundHalfInf(a0[i] + b0[i], 1);
    }
    predSet.preds[0] = pred0;
    if (texCoordPredEnabled) {
      const auto& gp0 = neighbs[0].gpred;
      const auto A0 = _attrCtx.position(gp0[0]);
      const auto B0 = _attrCtx.position(gp0[1]);
      const auto D0 = _attrCtx.position(neighbs[0].gindex);
      ASubVec pred1(0), pred2(0), pred3(0);
      computeTexCoordinatesPrediction(a0, b0, A0, B0, D0, pred1.data(), pred2.data());
      for (int32_t i = 0; i < dim; ++i) {
        pred3[i] = b0[i];
      }
      predSet.count = 4;
      predSet.preds[1] = pred1;
      predSet.preds[2] = pred2;
      predSet.preds[3] = pred3;
      collapsePredictors({{0, 1}}, predSet);
    } else {
      predSet.count = 1;
    }
    return PredictionConfig::TWO_NEIGHBORS;
  } else if (ap0[0] >= 0) {
    const auto a0 = getAttribute(ap0[0]);
    ASubVec pred0(0);
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = a0[i];
    }
    predSet.preds[0] = pred0;
    predSet.count = 1;
    return PredictionConfig::ONE_NEIGHBORS;
  } else {
    predSet.count = 1;
    predSet.preds[0] = std::nullopt;
    const int32_t selection[] = {0, 3, 7};
    for (const auto k : selection) {
      const auto pindex = _cachePreds.get(k);
      if (pindex == -1) {
        break;
      }
      ASubVec pred;
      const auto attr = getAttribute(pindex);
      for (int32_t i = 0; i < dim; ++i) {
        pred[i] = attr[i];
      }
      predSet.preds[predSet.count++] = pred;
    }
    return PredictionConfig::ZERO_NEIGHBORS;
  }
}

PredictionConfig
CornerVertexAttributeNormalPredictor::computePredictors(
  const int32_t attrIndex, AttributePredictorSet& predSet) const
{
  assert(_attrCtx.componentsPerVector() == 3);
  AttributePredictionInfo pinfo;
  predSet.predInfo = _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  const auto& neighbs = pinfo.neighbs;
  const auto& ap0 = neighbs[0].apred;
  const auto& ap1 = neighbs[1].apred;
  const auto& predNormal = _predNormals[attrIndex];
  if (ap1[2] >= 0 && !predSet.predInfo) {
    assert(ap1[0] >= 0 && ap1[1] >= 0);
    assert(ap0[0] >= 0 && ap0[1] >= 0 && ap0[2] >= 0);
    const auto a1 = getAttribute(ap1[0]);
    const auto b1 = getAttribute(ap1[1]);
    const auto c1 = getAttribute(ap1[2]);
    ASubVec a01, b01, c01;
    computeAttributeSums(pinfo, a01, b01, c01);

    ASubVec pred0, pred1, pred2, pred3;
    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = divExp2RoundHalfInf(_mpredWeights[0] * a01[i] + 
                                     _mpredWeights[1] * b01[i] + 
                                     _mpredWeights[2] * c01[i], 5);
      pred1[i] = predNormal[i];
      pred2[i] = divExp2RoundHalfInf(2 * b01[i] - a01[i], 1);
      pred3[i] = a1[i] + b1[i] - c1[i];
    }
    predSet.count = 4;
    predSet.preds[0] = pred0;
    predSet.preds[1] = pred1;
    predSet.preds[2] = pred2;
    predSet.preds[3] = pred3;
    predSet.isAccurate = true;
    collapsePredictors({{0, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 3}}, predSet);
    return PredictionConfig::SIX_NEIGHBORS;
  } else if (ap0[2] >= 0) {
    assert(ap0[0] >= 0 && ap0[1] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    const auto c0 = getAttribute(ap0[2]);
    constexpr int32_t predOrderCandicate[2][4] = {{0, 1, 2, 3}, {1, 2, 0, 3}};
    const auto& predOrder = predOrderCandicate[bool(predSet.predInfo)];
    ASubVec pred0, pred1, pred2, pred3;

    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = divExp2RoundHalfInf(_spredWeights[0] * a0[i] +
                                     _spredWeights[1] * b0[i] +
                                     _spredWeights[2] * c0[i], 5);
      pred1[i] = predNormal[i];
      pred2[i] = a0[i] + b0[i] - c0[i];
      pred3[i] = b0[i];
    }
    predSet.count = 4;
    predSet.preds[predOrder[0]] = pred0;
    predSet.preds[predOrder[1]] = pred1;
    predSet.preds[predOrder[2]] = pred2;
    predSet.preds[predOrder[3]] = pred3;
    predSet.isAccurate = true;
    collapsePredictors({{0, 1}, {0, 2}}, predSet);
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (ap0[1] >= 0) {
    assert(ap0[0] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    ASubVec pred0, pred1, pred2, pred3;
    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = divExp2RoundHalfInf(a0[i] + b0[i], 1);
    }
    for (int32_t i = 0; i < 3; ++i) {
      pred1[i] = predNormal[i];
      pred2[i] = b0[i];
      pred3[i] = a0[i];
    }
    predSet.count = 4;
    predSet.preds[0] = pred0;
    predSet.preds[1] = pred1;
    predSet.preds[2] = pred2;
    predSet.preds[3] = pred3;
    collapsePredictors({{0, 1}, {0, 2}}, predSet);
    return PredictionConfig::TWO_NEIGHBORS;
  } else if (ap0[0] >= 0) {
    const auto a0 = getAttribute(ap0[0]);
    ASubVec pred0, pred1;
    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = a0[i];
      pred1[i] = predNormal[i];
    }
    predSet.count = 2;
    predSet.preds[0] = pred0;
    predSet.preds[1] = pred1;
    collapsePredictors({{0, 1}}, predSet);
    return PredictionConfig::ONE_NEIGHBORS;
  } else {
    predSet.count = 2;
    predSet.preds[0] = std::nullopt;
    ASubVec pred1;
    for (int32_t i = 0; i < 3; ++i) {
      pred1[i] = predNormal[i];
    }
    predSet.preds[1] = pred1;
    const int32_t selection[] = {0, 3 /*, 7*/};
    for (const auto k : selection) {
      const auto pindex = _cachePreds.get(k);
      if (pindex == -1) {
        break;
      }
      ASubVec pred;
      const auto attr = getAttribute(pindex);
      for (int32_t i = 0; i < 3; ++i) {
        pred[i] = attr[i];
      }
      predSet.preds[predSet.count++] = pred;
    }
    return PredictionConfig::ZERO_NEIGHBORS;
  }
}

bool
CornerVertexAttributeNormalPredictor::computeResidual(
  const int32_t* const attribute,
  const std::optional<ASubVec>& predictor,
  ASubVec& residual) const
{
  assert(attribute != nullptr);
  assert(_attrCtx.componentsPerVector() == 3);

  if (!predictor.has_value()) {
    // NB: need to offset to ensure unsigned residual
    const auto& offset = _attrCtx.attributeOrigin();
    residual[0] = attribute[0] - offset[0];
    residual[1] = attribute[1] - offset[1];
    residual[2] = attribute[2] - offset[2];
    assert(residual[0] >= 0);
    assert(residual[1] >= 0);
    assert(residual[2] >= 0);
    return true;
  }

  const auto spred = predictor.value();
  const auto a0 = std::abs(spred[0]);
  const auto a1 = std::abs(spred[1]);
  const auto a2 = std::abs(spred[2]);
  int64_t x, y, z, px, py, pz;
  if (a0 >= a1 && a0 >= a2) {
    px = predictor.value()[1];
    py = predictor.value()[2];
    pz = predictor.value()[0];
    x = attribute[1];
    y = attribute[2];
    z = attribute[0];
  } else if (a1 >= a2) {
    px = predictor.value()[0];
    py = predictor.value()[2];
    pz = predictor.value()[1];
    x = attribute[0];
    y = attribute[2];
    z = attribute[1];
  } else {
    px = predictor.value()[0];
    py = predictor.value()[1];
    pz = predictor.value()[2];
    x = attribute[0];
    y = attribute[1];
    z = attribute[2];
  }
  residual[0] = int32_t(x - px);
  residual[1] = int32_t(y - py);
  const auto rx = std::abs(residual[0]);
  const auto ry = std::abs(residual[1]);
  const auto r = rx + ry;
  if (r == 0) {
    residual[2] = int32_t(z - pz);
  } else {
    const auto oneOcs = _attrCtx.oneOcs();
    const auto D2 = int64_t(oneOcs) * oneOcs;
    const auto apz2 =
      approximateSqrt(uint64_t(std::max(int64_t(0), D2 - x * x - y * y)));
    const auto pz2 = pz >= 0 ? apz2 : -apz2;
    residual[2] = int32_t(z - pz2);
  }
  return false;
}

void
CornerVertexAttributeNormalPredictor::computeAttribute(
  const std::optional<ASubVec>& predictor,
  const ASubVec& residual,
  int32_t* const attribute) const
{
  assert(attribute != nullptr);
  assert(_attrCtx.componentsPerVector() == 3);

  if (!predictor.has_value()) {
    const auto& offset = _attrCtx.attributeOrigin();
    attribute[0] = residual[0] + offset[0];
    attribute[1] = residual[1] + offset[1];
    attribute[2] = residual[2] + offset[2];
    return;
  }

  const auto spred = predictor.value();
  const auto a0 = std::abs(spred[0]);
  const auto a1 = std::abs(spred[1]);
  const auto a2 = std::abs(spred[2]);
  int32_t px, py, pz;
  int32_t x, y, z;
  if (a0 >= a1 && a0 >= a2) {
    pz = spred[0];
    px = spred[1];
    py = spred[2];
    computeAttribute(residual, px, py, pz, _attrCtx.oneOcs(), x, y, z);
    attribute[0] = z;
    attribute[1] = x;
    attribute[2] = y;
  } else if (a1 >= a2) {
    px = spred[0];
    pz = spred[1];
    py = spred[2];
    computeAttribute(residual, px, py, pz, _attrCtx.oneOcs(), x, y, z);
    attribute[0] = x;
    attribute[1] = z;
    attribute[2] = y;
  } else {
    px = spred[0];
    py = spred[1];
    pz = spred[2];
    computeAttribute(residual, px, py, pz, _attrCtx.oneOcs(), x, y, z);
    attribute[0] = x;
    attribute[1] = y;
    attribute[2] = z;
  }
}

void
CornerVertexAttributeNormalPredictor::computeAttribute(
  const ASubVec& residual,
  const int32_t px,
  const int32_t py,
  const int32_t pz,
  const int32_t oneOcs,
  int32_t& x,
  int32_t& y,
  int32_t& z)
{
  const auto rx = std::abs(residual[0]);
  const auto ry = std::abs(residual[1]);
  const auto r = rx + ry;
  x = residual[0] + px;
  y = residual[1] + py;
  if (r == 0) {
    z = residual[2] + pz;
  } else {
    const auto D2 = int64_t(oneOcs) * oneOcs;
    const auto apz2 =
        int32_t(approximateSqrt(uint64_t(std::max(int64_t(0), D2 - x * x - y * y))));
    z = residual[2] + (pz >= 0 ? apz2 : -apz2);
  }
}

void
CornerVertexAttributeOctahedralNormalPredictor::computeAttributeSums(
  const AttributePredictionInfo& pinfo,
  ASubVec& a01,
  ASubVec& b01,
  ASubVec& c01,
  const ASubVec& predNormal) const
{
  const auto oneOcs = _attrCtx.oneOcs();

  const auto& neighbs = pinfo.neighbs;
  const auto& ap0 = neighbs[0].apred;
  const auto& ap1 = neighbs[1].apred;
  assert(ap1[0] >= 0 && ap1[1] >= 0 && ap1[2] >= 0);
  assert(ap0[0] >= 0 && ap0[1] >= 0 && ap0[2] >= 0);

  const auto a0 = computeAlignedOctahedronTransformWithRef(
    getAttribute(ap0[0]), predNormal, oneOcs);
  const auto b0 = computeAlignedOctahedronTransformWithRef(
    getAttribute(ap0[1]), predNormal, oneOcs);
  const auto c0 = computeAlignedOctahedronTransformWithRef(
    getAttribute(ap0[2]), predNormal, oneOcs);
  const auto a1 = computeAlignedOctahedronTransformWithRef(
    getAttribute(ap1[0]), predNormal, oneOcs);
  const auto b1 = computeAlignedOctahedronTransformWithRef(
    getAttribute(ap1[1]), predNormal, oneOcs);
  const auto c1 = computeAlignedOctahedronTransformWithRef(
    getAttribute(ap1[2]), predNormal, oneOcs);

  const auto dim = activeComponentsPerVector();

  if (ap0[0] == ap1[1]) {
    for (int32_t i = 0; i < dim; ++i) {
      a01[i] = a0[i] + b1[i];
      b01[i] = b0[i] + a1[i];
      c01[i] = c0[i] + c1[i];
    }
  } else if (ap0[1] == ap1[0]) {
    for (int32_t i = 0; i < dim; ++i) {
      a01[i] = b0[i] + a1[i];
      b01[i] = a0[i] + b1[i];
      c01[i] = c0[i] + c1[i];
    }
  } else {
    for (int32_t i = 0; i < dim; ++i) {
      a01[i] = a0[i] + a1[i];
      b01[i] = b0[i] + b1[i];
      c01[i] = c0[i] + c1[i];
    }
  }
}

PredictionConfig
CornerVertexAttributeOctahedralNormalPredictor::computePredictors(
  const int32_t attrIndex, AttributePredictorSet& predSet) const
{
  const auto oneOcs = _attrCtx.oneOcs();
  assert(_attrCtx.componentsPerVector() == 3);
  AttributePredictionInfo pinfo;
  predSet.predInfo = _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  const auto& neighbs = pinfo.neighbs;
  const auto& ap0 = neighbs[0].apred;
  const auto& ap1 = neighbs[1].apred;
  const auto& predNormal = _predNormals[attrIndex];

  auto checkNormalized = [&]() {
    for (int i = 0; i < predSet.count; i++) {
      auto& pred = predSet.preds[i];
      if (!pred.has_value())
        continue;
      int32_t l1norm = 0;
      for (int k = 0; k < 3; k++) {
        l1norm += std::abs(pred.value()[k]);
      }
      if (l1norm != oneOcs) {
        return false;
      }
    }
    return true;
  };

  if (ap1[2] >= 0 && !predSet.predInfo) {
    assert(ap1[0] >= 0 && ap1[1] >= 0);
    assert(ap0[0] >= 0 && ap0[1] >= 0 && ap0[2] >= 0);
    ASubVec ref(0);
    for (int32_t i = 0; i < 2; i++) {
      const auto r0 = getAttribute(ap0[i]);
      const auto r1 = getAttribute(ap1[i]);
      for (int32_t k = 0; k < 3; k++) {
        ref[k] += r0[k];
        ref[k] += r1[k];
      }
    }
    const auto a1 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap1[0]), ref, oneOcs);
    const auto b1 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap1[1]), ref, oneOcs);
    const auto c1 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap1[2]), ref, oneOcs);
    ASubVec a01, b01, c01;
    computeAttributeSums(pinfo, a01, b01, c01, ref);
    ASubVec pred0, pred1, pred2, pred3;
    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = divExp2RoundHalfInf(_mpredWeights[0] * a01[i] + 
                                     _mpredWeights[1] * b01[i] + 
                                     _mpredWeights[2] * c01[i], 5);
      pred1[i] = predNormal[i];
      pred2[i] = divExp2RoundHalfInf(2 * b01[i] - a01[i], 1);
      pred3[i] = a1[i] + b1[i] - c1[i];
    }
    // pred1 is already in correct format
    computeInverseAlignedOctahedronTransform(pred0, ref, {}, oneOcs);
    computeInverseAlignedOctahedronTransform(pred2, ref, {}, oneOcs);
    computeInverseAlignedOctahedronTransform(pred3, ref, {}, oneOcs);
    predSet.count = 4;
    predSet.preds[0] = pred0;
    predSet.preds[1] = pred1;
    predSet.preds[2] = pred2;
    predSet.preds[3] = pred3;
    predSet.isAccurate = true;
    assert(checkNormalized());
    collapsePredictors(
      {{0, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 3}}, predSet);
    return PredictionConfig::SIX_NEIGHBORS;
  } else if (ap0[2] >= 0) {
    assert(ap0[0] >= 0 && ap0[1] >= 0);
    ASubVec ref(0);
    for (int32_t i = 0; i < 2; i++) {
      const auto r = getAttribute(ap0[i]);
      for (int32_t k = 0; k < 3; k++) {
        ref[k] += r[k];
      }
    }
    const auto a0 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap0[0]), ref, oneOcs);
    const auto b0 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap0[1]), ref, oneOcs);
    const auto c0 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap0[2]), ref, oneOcs);
    constexpr int32_t predOrderCandicate[2][4] = {{0, 1, 2, 3}, {1, 2, 0, 3}};
    const auto& predOrder = predOrderCandicate[bool(predSet.predInfo)];
    ASubVec pred0, pred1, pred2, pred3;
    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = divExp2RoundHalfInf(_spredWeights[0] * a0[i] +
                                     _spredWeights[1] * b0[i] +
                                     _spredWeights[2] * c0[i], 5);
      pred1[i] = predNormal[i];
      pred2[i] = a0[i] + b0[i] - c0[i];
      pred3[i] = b0[i];
    }
    // pred1 is already in correct format
    computeInverseAlignedOctahedronTransform(pred0, ref, {}, oneOcs);
    computeInverseAlignedOctahedronTransform(pred2, ref, {}, oneOcs);
    computeInverseAlignedOctahedronTransform(pred3, ref, {}, oneOcs);
    predSet.count = 4;
    predSet.preds[predOrder[0]] = pred0;
    predSet.preds[predOrder[1]] = pred1;
    predSet.preds[predOrder[2]] = pred2;
    predSet.preds[predOrder[3]] = pred3;
    predSet.isAccurate = true;
    assert(checkNormalized());
    collapsePredictors({{0, 1}, {0, 2}}, predSet);
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (ap0[1] >= 0) {
    assert(ap0[0] >= 0);
    ASubVec ref(0);
    for (int32_t i = 0; i < 2; i++) {
      const auto r = getAttribute(ap0[i]);
      for (int32_t k = 0; k < 3; k++) {
        ref[k] += r[k];
      }
    }
    const auto a0 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap0[0]), ref, oneOcs);
    const auto b0 = computeAlignedOctahedronTransformWithRef(
      getAttribute(ap0[1]), ref, oneOcs);
    ASubVec pred0, pred1, pred2, pred3;
    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = divExp2RoundHalfInf(a0[i] + b0[i], 1);
    }
    for (int32_t i = 0; i < 3; ++i) {
      pred1[i] = predNormal[i];
      pred2[i] = b0[i];
      pred3[i] = a0[i];
    }
    // pred1 is already in correct format
    computeInverseAlignedOctahedronTransform(pred0, ref, {}, oneOcs);
    computeInverseAlignedOctahedronTransform(pred2, ref, {}, oneOcs);
    computeInverseAlignedOctahedronTransform(pred3, ref, {}, oneOcs);
    predSet.count = 4;
    predSet.preds[0] = pred0;
    predSet.preds[1] = pred1;
    predSet.preds[2] = pred2;
    predSet.preds[3] = pred3;

    collapsePredictors({{0, 1}, {0, 2}}, predSet);
    assert(checkNormalized());
    return PredictionConfig::TWO_NEIGHBORS;
  } else if (ap0[0] >= 0) {
    ASubVec pred0, pred1;
    const auto a0 = getAttribute(ap0[0]);
    for (int32_t i = 0; i < 3; ++i) {
      pred0[i] = a0[i];
      pred1[i] = predNormal[i];
    }
    predSet.count = 2;
    predSet.preds[0] = pred0;
    predSet.preds[1] = pred1;
    assert(checkNormalized());
    collapsePredictors({{0, 1}}, predSet);
    return PredictionConfig::ONE_NEIGHBORS;
  } else {
    predSet.count = 2;
    predSet.preds[0] = std::nullopt;
    ASubVec pred1;
    for (int32_t i = 0; i < 3; ++i) {
      pred1[i] = predNormal[i];
    }
    predSet.preds[1] = pred1;
    const int32_t selection[] = {0, 3 /*, 7*/};
    for (const auto k : selection) {
      const auto pindex = _cachePreds.get(k);
      if (pindex == -1) {
        break;
      }
      const auto attr = getAttribute(pindex);
      for (int32_t i = 0; i < 3; ++i) {
        pred1[i] = attr[i];
      }
      predSet.preds[predSet.count++] = pred1;
    }
    assert(checkNormalized());
    return PredictionConfig::ZERO_NEIGHBORS;
  }
}

bool
CornerVertexAttributeOctahedralNormalPredictor::computeResidual(
  const int32_t* const attribute,
  const std::optional<ASubVec>& predictor,
  ASubVec& residual) const
{
  assert(attribute != nullptr);
  assert(_attrCtx.componentsPerVector() == 3);
  const auto oneOcs = _attrCtx.oneOcs();

  ASubVec predictorOcta = ASubVec {0, 0, oneOcs};
  if (predictor.has_value()) {
    ASubVec predictor0;
    for (int i = 0; i < 3; i++) {
      predictor0[i] = predictor.value()[i];
      assert(std::abs(predictor0[i]) <= oneOcs);
    }
    predictorOcta = predictor0;
  }

  ASubVec normal;
  int32_t l1norm = 0;
  for (int i = 0; i < 3; i++) {
    normal[i] = attribute[i];
    l1norm += std::abs(normal[i]);
  }
  assert(l1norm == oneOcs);

  computeAlignedOctahedronTransform(normal, predictorOcta, oneOcs);

  residual[2] = 0;
  if (!predictor.has_value()) {
    residual[0] = normal[0] + oneOcs;
    residual[1] = normal[1] + oneOcs;
  } else {
    const int32_t mod = 2 * oneOcs + 1;
    residual[0] = (normal[0] - predictorOcta[0] + mod) % mod;
    residual[1] = (normal[1] - predictorOcta[1] + mod) % mod;
    residual[0] -= residual[0] > oneOcs ? mod : 0;
    residual[1] -= residual[1] > oneOcs ? mod : 0;
  }

  return !predictor.has_value();
}

void
CornerVertexAttributeOctahedralNormalPredictor::computeAttribute(
  const std::optional<ASubVec>& predictor,
  const ASubVec& residual,
  int32_t* const attribute) const
{
  assert(attribute != nullptr);
  assert(_attrCtx.componentsPerVector() == 3);
  const auto oneOcs = _attrCtx.oneOcs();

  ASubVec predictor0;
  if (!predictor.has_value()) {
    predictor0 = ASubVec {0, 0, oneOcs};
  } else {
    for (int i = 0; i < 3; i++) {
      predictor0[i] = predictor.value()[i];
    }
  }

  ASubVec predictorOcta = computeAlignedOctahedronTransform(predictor0);

  ASubVec normal;
  if (!predictor.has_value()) {
    normal[0] = residual[0] - oneOcs;
    normal[1] = residual[1] - oneOcs;
  } else {
    const int32_t mod = 2 * oneOcs + 1;
    normal[0] = (predictorOcta[0] + residual[0] + mod) % mod;
    normal[1] = (predictorOcta[1] + residual[1] + mod) % mod;
    normal[0] -= normal[0] > oneOcs ? mod : 0;
    normal[1] -= normal[1] > oneOcs ? mod : 0;
  }

  computeInverseAlignedOctahedronTransform(normal, predictor0, oneOcs);

  for (int i = 0; i < 3; i++) {
    attribute[i] = normal[i];
  }
}
}  // namespace pmc
