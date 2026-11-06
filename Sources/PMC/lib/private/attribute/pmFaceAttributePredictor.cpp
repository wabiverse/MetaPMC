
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

#include <lib/private/attribute/pmFaceAttributePredictor.hpp>

namespace pmc {

void
FaceAttributeLinearPredictor::updateMultiwayPredictionCosts(
    const int32_t attrIndex)
{
  assert(0); // multiway prediction for face attributes is not enabled
  return;
}

void
FaceAttributeLinearPredictor::updateSinglewayPredictionCosts(
    const int32_t attrIndex)
{
  assert(0); // singleway prediction for face attributes is not enabled
  return;
}

PredictionConfig
FaceAttributeLinearPredictor::computePredictors(
   const int32_t attrIndex, AttributePredictorSet& predSet) const
{
  const auto dim = activeComponentsPerVector();
  AttributePredictionInfo pinfo;
  predSet.predInfo = _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  predSet.preds.fill(ASubVec());
  const auto& neighbs = pinfo.neighbs;
  const auto& ap0 = neighbs[0].apred;
  if (ap0[2] >= 0) {
    assert(ap0[0] >= 0 && ap0[1] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    const auto c0 = getAttribute(ap0[2]);
    auto& pred0 = predSet.preds[0].value();
    auto& pred1 = predSet.preds[1].value();
    auto& pred2 = predSet.preds[2].value();
    auto& pred3 = predSet.preds[3].value();
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = median(a0[i], b0[i], c0[i]);
      pred1[i] = a0[i];
      pred2[i] = b0[i];
      pred3[i] = c0[i];
    }
    predSet.count = 4;
    collapsePredictors({{0, 1}}, predSet);
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (ap0[1] >= 0) {
    assert(ap0[0] >= 0);
    const auto a0 = getAttribute(ap0[0]);
    const auto b0 = getAttribute(ap0[1]);
    auto& pred0 = predSet.preds[0].value();
    auto& pred1 = predSet.preds[1].value();
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = a0[i];
      pred1[i] = b0[i];
    }
    predSet.count = 2;
    collapsePredictors({{0, 1}}, predSet);
    return PredictionConfig::TWO_NEIGHBORS;
  } else if (ap0[0] >= 0) {
    const auto a0 = getAttribute(ap0[0]);
    auto& pred0 = predSet.preds[0].value();
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = a0[i];
    }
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
      auto& pred = predSet.preds[predSet.count++].value();
      const auto attr = getAttribute(pindex);
      for (int32_t i = 0; i < dim; ++i) {
        pred[i] = attr[i];
      }
    }
    return PredictionConfig::ZERO_NEIGHBORS;
  }
}

PredictionConfig
FaceAttributeGeometryGuidedPredictor::computePredictors(
  const int32_t attrIndex, AttributePredictorSet& predSet) const
{
  const auto dim = activeComponentsPerVector();
  AttributePredictionInfo pinfo;
  predSet.predInfo = _attrCtx.predictionNeighborhoodInfo(attrIndex, pinfo);
  predSet.preds.fill(ASubVec());
  const auto& neighb0 = pinfo.neighbs[0];
  const auto& ap0 = neighb0.apred;
  const auto &gp0 = neighb0.gpred;

  if (ap0[2] >= 0) {
    assert(ap0[0] >= 0 && ap0[1] >= 0);

    // determine predictors order based on
    // increasing distances to the current face centroid D0
    const auto D0 = _attrCtx.faceCentroid(neighb0.gindex);
    const auto dA = norm2<int64_t>(D0 - _attrCtx.faceCentroid(gp0[0]));
    const auto dB = norm2<int64_t>(D0 - _attrCtx.faceCentroid(gp0[1]));
    const auto dC = norm2<int64_t>(D0 - _attrCtx.faceCentroid(gp0[2]));
    Vec3<int32_t> order;
    if (dA <= dB && dA <= dC) {
      order = dB <= dC ? Vec3<int32_t>(0, 1, 2) : Vec3<int32_t>(0, 2, 1);
    } else if (dB <= dC) {
      order = dA <= dC ? Vec3<int32_t>(1, 0, 2) : Vec3<int32_t>(1, 2, 0);
    } else {
      order = dA <= dB ? Vec3<int32_t>(2, 0, 1) : Vec3<int32_t>(2, 1, 0);
    }

    const auto a0 = getAttribute(ap0[order[0]]);
    const auto b0 = getAttribute(ap0[order[1]]);
    const auto c0 = getAttribute(ap0[order[2]]);
    auto& pred0 = predSet.preds[0].value();
    auto& pred1 = predSet.preds[1].value();
    auto& pred2 = predSet.preds[2].value();
    auto& pred3 = predSet.preds[3].value();
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = median(a0[i], b0[i], c0[i]);
      pred1[i] = a0[i];
      pred2[i] = b0[i];
      pred3[i] = c0[i];
    }
    predSet.count = 4;
    collapsePredictors({{0, 1}}, predSet);
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (ap0[1] >= 0) {
    assert(ap0[0] >= 0);
    // determine predictors order based on
    // increasing distances to the current face centroid D0
    const auto D0 = _attrCtx.faceCentroid(neighb0.gindex);
    const auto dA = norm2<int64_t>(D0 - _attrCtx.faceCentroid(gp0[0]));
    const auto dB = norm2<int64_t>(D0 - _attrCtx.faceCentroid(gp0[1]));
    const auto order = dA <= dB ? Vec2<int32_t>(0, 1) : Vec2<int32_t>(1, 0);

    const auto a0 = getAttribute(ap0[order[0]]);
    const auto b0 = getAttribute(ap0[order[1]]);
    auto& pred0 = predSet.preds[0].value();
    auto& pred1 = predSet.preds[1].value();
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = a0[i];
      pred1[i] = b0[i];
    }
    predSet.count = 2;
    collapsePredictors({{0, 1}}, predSet);
    return PredictionConfig::TWO_NEIGHBORS;
  } else if (ap0[0] >= 0) {
    const auto a0 = getAttribute(ap0[0]);
    auto& pred0 = predSet.preds[0].value();
    for (int32_t i = 0; i < dim; ++i) {
      pred0[i] = a0[i];
    }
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
      auto& pred = predSet.preds[predSet.count++].value();
      const auto attr = getAttribute(pindex);
      for (int32_t i = 0; i < dim; ++i) {
        pred[i] = attr[i];
      }
    }
    return PredictionConfig::ZERO_NEIGHBORS;
  }
}

}  // namespace pmc
