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

#include <lib/private/geometry/pmGeometryPredictor.hpp>

namespace pmc {

GVec
GeometryLinearPredictor::reflect(
  const GVec& a, const GVec& b, const GVec& c) const
{
  const auto dp = dot<int64_t>(b - a, c - a + c - b);
  if (dp < 0) {
    return a + a - c;
  } else {
    return b + b - c;
  }
}

Error
GeometryBasePredictor::init(
  const int32_t singlewayLog2UpdatePeriod,
  const int32_t multiwayLog2UpdatePeriod,
  const int32_t singlewayRunningWeightsLog2UpdatePeriod,
  const int32_t multiwayRunningWeightsLog2UpdatePeriod,
  const bool singlewayInitialWeightsPresent,
  const int32_t* singlewayInitialWeights,
  const bool multiwayInitialWeightsPresent,
  const int32_t* multiwayInitialWeights,
  const int32_t predictionRefinementLog2Threshold,
  const int32_t translationRefinementLog2Threshold,
  const int32_t translationRefinementCostLog2UpdateCount,
  const int32_t ccCount)
{
  if (singlewayLog2UpdatePeriod == 0) {
    _spredInfo.updateInitialPeriod = 0;
    _spredInfo.updateMaxPeriod = 0;
  } else {
    _spredInfo.updateInitialPeriod = 1;
    _spredInfo.updateMaxPeriod = 1 << singlewayLog2UpdatePeriod;
  }
  if (multiwayLog2UpdatePeriod == 0) {
    _mpredInfo.updateInitialPeriod = 0;
    _mpredInfo.updateMaxPeriod = 0;
  } else {
    _mpredInfo.updateInitialPeriod = 1;
    _mpredInfo.updateMaxPeriod = 1 << multiwayLog2UpdatePeriod;
  }
  _spredInfo.runningWeightsUpdatePeriod = 
    1 << singlewayRunningWeightsLog2UpdatePeriod;
  _mpredInfo.runningWeightsUpdatePeriod = 
    1 << multiwayRunningWeightsLog2UpdatePeriod;
  _spredInfo.updatePeriod = _spredInfo.updateInitialPeriod;
  _mpredInfo.updatePeriod = _mpredInfo.updateInitialPeriod;
  _spredInfo.untilNextUpdate = _spredInfo.updatePeriod;
  _mpredInfo.untilNextUpdate = _mpredInfo.updatePeriod;
  _predRefiThreshold = 1 << predictionRefinementLog2Threshold;
  _transRefiThreshold = 1 << translationRefinementLog2Threshold;
  transRefiUpdateCount = 
    std::max(2, 1 << translationRefinementCostLog2UpdateCount);
  transRefiUpdateCounter = 0;
  predRefiMode.resize(ccCount, 0);
  _cachePreds = LocalCache<2>(-1);

  _clip.min = 0;
  _clip.max = _geomCtx.valueMax();

  return Error::OK;
}

void
GeometryBasePredictor::collapsePredictors(
  std::initializer_list<std::pair<int32_t,int32_t>> predIndices,
  GeometryPredictorSet& predSet) const
{
  // Collapse predicted values into one value if there exists a pair of equal
  // predicted values at any of the given predictor index pairs.
  for (const auto& indices : predIndices) {
    if (!predSet.preds[indices.first] || !predSet.preds[indices.second])
      continue;

    if (predSet.preds[indices.first] == predSet.preds[indices.second]) {
      // Predicted values are the same in this predictor pair.
      predSet.preds[0] = predSet.preds[indices.first];
      predSet.count = 1;
      return;
    }
  }
}

void
GeometryLinearPredictor::updateMultiwayPredictionCosts(
  const int32_t vertexIndex)
{
  if (_mpredInfo.updatePeriod == 0) {
    return;
  }
  const auto& positions = _geomCtx.positions();
  const auto position = positions[vertexIndex];
  const auto p0 = _geomCtx.vertexPredictionNeighborhood0(vertexIndex);
  const auto p1 = _geomCtx.vertexPredictionNeighborhood1(vertexIndex);
  assert(p1[0] >= 0 && p1[1] >= 0 && p1[2] >= 0);
  assert(p0[0] >= 0 && p0[1] >= 0 && p0[2] >= 0);
  const auto a0 = positions[p0[0]];
  const auto b0 = positions[p0[1]];
  const auto c0 = positions[p0[2]];
  const auto a1 = positions[p1[0]];
  const auto b1 = positions[p1[1]];
  const auto c1 = positions[p1[2]];
  const auto a01 = a0 + a1;
  const auto b01 = b0 + b1;
  const auto c01 = c0 + c1;
  constexpr int32_t steps[3] = {0, 1, -1};
  for (int32_t i = 0; i < 3; ++i) {
    const auto wa = _mpredRunningWeights[0] + steps[i];
    for (int32_t j = 0; j < 3; ++j) {
      const auto wb = _mpredRunningWeights[1] + steps[j];
      const auto wc = 16 - wa - wb;
      const auto pred = 
        divExp2RoundHalfInf(wa * a01 + wb * b01 + wc * c01, 5);
      const auto cost = norm1<int64_t>(position - pred);
      const auto mode = i * 3 + j;
      _mpredCosts[mode] += cost;
    }
  }
  _mpredCounter++;
  if (_mpredCounter == _mpredInfo.runningWeightsUpdatePeriod) {
    _mpredCounter = 0;
    int32_t pos;
    pos = int32_t(std::distance(_mpredCosts,
      std::min_element(_mpredCosts, _mpredCosts + 9)));
    const int32_t i = pos / 3;
    const int32_t j = pos % 3;
    const auto wa = _mpredRunningWeights[0] + steps[i];
    const auto wb = _mpredRunningWeights[1] + steps[j];
    _mpredRunningWeights = GVec{wa, wb, 16 - wa - wb};
    std::fill(_mpredCosts, _mpredCosts + 9, 0);
  }
}

void
GeometryLinearPredictor::updateSinglewayPredictionCosts(
  const int32_t vertexIndex, const int32_t spredIndex)
{
  if (_spredInfo.updatePeriod == 0) {
    return;
  }
  const auto& positions = _geomCtx.positions();
  const auto position = positions[vertexIndex];
  const auto p0 = _geomCtx.vertexPredictionNeighborhood0(vertexIndex);
  assert(p0[0] >= 0 && p0[1] >= 0 && p0[2] >= 0);
  const auto a0 = positions[p0[0]];
  const auto b0 = positions[p0[1]];
  const auto c0 = positions[p0[2]];
  constexpr int32_t steps[3] = {0, 1, -1};
  for (int32_t i = 0; i < 3; ++i) {
    const auto wa = _spredRunningWeights[spredIndex][0] + steps[i];
    for (int32_t j = 0; j < 3; ++j) {
      const auto wb = _spredRunningWeights[spredIndex][1] + steps[j];
      const auto wc = 32 - wa - wb;
      const auto pred = 
        divExp2RoundHalfInf(wa * a0 + wb * b0 + wc * c0, 5);
      const auto cost = norm1<int64_t>(position - pred);
      const auto mode = i * 3 + j;
      _spredCosts[spredIndex][mode] += cost;
    }
  }
  _spredCounter[spredIndex]++;
  if (_spredCounter[spredIndex] == _spredInfo.runningWeightsUpdatePeriod) {
    _spredCounter[spredIndex] = 0;
    int32_t pos;
    pos = int32_t(std::distance(_spredCosts[spredIndex],
      std::min_element(_spredCosts[spredIndex], _spredCosts[spredIndex] + 9)));
    const int32_t i = pos / 3;
    const int32_t j = pos % 3;
    const auto wa = _spredRunningWeights[spredIndex][0] + steps[i];
    const auto wb = _spredRunningWeights[spredIndex][1] + steps[j];
    _spredRunningWeights[spredIndex] = GVec{wa, wb, 32 - wa - wb};
    std::fill(_spredCosts[spredIndex], _spredCosts[spredIndex] + 9, 0);
  }
}

PredictionConfig
GeometryLinearPredictor::computePredictors(
  const int32_t vertexIndex,
  int32_t& shapeIndex,
  int32_t& spredIndex,
  GeometryPredictorSet& predSet,
  const int32_t predIndex,
  const int32_t ccIndex) const
{
  assert((predIndex < 0 && ccIndex == 0) ||
         (predIndex >= 0 && ccIndex > 0));
  const auto& positions = _geomCtx.positions();
  const auto p0 = _geomCtx.vertexPredictionNeighborhood0(vertexIndex);
  const auto p1 = _geomCtx.vertexPredictionNeighborhood1(vertexIndex);
  const auto p2 = _geomCtx.vertexPredictionNeighborhood2(vertexIndex);

  auto& predInfo = _geomCtx.vertexPredInfo(vertexIndex);
  if (predIndex >= 0) {
    predInfo = predSet.predInfo;
  } else if (predInfo == 3) {
    assert(p2[0] >= 0 && p2[1] >= 0 && p2[2] >= 0);
    // Fall back to basic prediction when hexagon edges have insufficient
    // resolution on the quantization grid or the hexagon is not regular enough.
    if (!useHexagon(vertexIndex)) {
      predInfo = 0;
    }
  }

  if (predInfo == 3) {
    // Hexagon prediction.
    const auto a0 = positions[p0[0]];
    const auto b0 = positions[p0[1]];
    const auto c0 = positions[p0[2]];
    const auto a1 = positions[p1[0]];
    const auto b1 = positions[p1[1]];
    const auto c1 = positions[p1[2]];
    const auto a01 = a0 + a1;
    const auto b01 = b0 + b1;
    const auto c01 = c0 + c1;
    if (predIndex < 0 || predIndex == 0)
      predSet.preds[0] = hexagon(vertexIndex);
    if (predIndex < 0 || predIndex == 1)
      predSet.preds[1] = divExp2RoundHalfInf(2 * b01 - a01, 1);
    if (predIndex < 0 || predIndex == 2)
      predSet.preds[2] = a1 + b1 - c1;
    if (predIndex < 0 || predIndex == 3)
      predSet.preds[3] = a0 + b0 - c0;
    if (predIndex < 0) {
      const auto ang = computeApproximateDiamondAngle(a0 - c0, b0 - c0) >> 1;
      shapeIndex = clamp(ang - 2, 0, 7);
      predSet.count = 4;
      predSet.predInfo = 3;
      predSet.isAccurate = true;
      collapsePredictors({{0, 1}}, predSet);
    }
    return PredictionConfig::SIX_NEIGHBORS;
  } else if (predInfo) {
    // quad tromino / within parallelogram prediction
    const auto a0 = positions[p0[0]];
    const auto b0 = positions[p0[1]];
    const auto c0 = positions[p0[2]];
    int32_t ang;
    if (predIndex < 0 || predIndex == 0)
      // this is within parallelogram prediction
      predSet.preds[0] = a0 + b0 - c0;
    if (predIndex < 0 || predIndex == 1) {
      if (predIndex < 0) {
        ang = computeApproximateDiamondAngle(a0 - c0, b0 - c0) >> 1;
        spredIndex = ang < 6 ? 0 : 1;
      }
      predSet.preds[1] = divExp2RoundHalfInf(
        _spredWeights[spredIndex][0] * a0 + 
        _spredWeights[spredIndex][1] * b0 + 
        _spredWeights[spredIndex][2] * c0, 5);
    }      
    if (predInfo == 1) {
      if (predIndex < 0 || predIndex == 2)
        predSet.preds[2] = b0;
      if (predIndex < 0 || predIndex == 3)
        predSet.preds[3] = a0;
    } else {
      if (predIndex < 0 || predIndex == 2)
        predSet.preds[2] = quadTrominoParallelograms(vertexIndex);
      if (predIndex < 0 || predIndex == 3)
        predSet.preds[3] = divExp2RoundHalfInf(a0 + b0, 1);
    }
    if (predIndex < 0) {
      shapeIndex = clamp(ang - 2, 0, 7);
      predSet.count = 4;
      predSet.predInfo = predInfo;
      predSet.isAccurate = true;
      if (predInfo == 1) {
        collapsePredictors({{0, 1}}, predSet);
      } else {
        collapsePredictors({{0, 1}, {0, 2}}, predSet);
      }
    }
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (p1[2] >= 0) {
    assert(p1[0] >= 0 && p1[1] >= 0);
    assert(p0[0] >= 0 && p0[1] >= 0 && p0[2] >= 0);
    const auto a0 = positions[p0[0]];
    const auto b0 = positions[p0[1]];
    const auto c0 = positions[p0[2]];
    const auto a1 = positions[p1[0]];
    const auto b1 = positions[p1[1]];
    const auto c1 = positions[p1[2]];
    const auto a01 = a0 + a1;
    const auto b01 = b0 + b1;
    const auto c01 = c0 + c1;
    if (predIndex < 0 || predIndex == 0) {
      predSet.preds[0] = divExp2RoundHalfInf(
        _mpredWeights[0] * a01 +
        _mpredWeights[1] * b01 +
        _mpredWeights[2] * c01, 5);
    }
    if (predIndex < 0 || predIndex == 1)
      predSet.preds[1] = divExp2RoundHalfInf(2 * b01 - a01, 1);
    if (predIndex < 0 || predIndex == 2)
      predSet.preds[2] = a1 + b1 - c1;
    if (predIndex < 0 || predIndex == 3)
      predSet.preds[3] = a0 + b0 - c0;
    if (_geomCtx.geometryMeshpartInfo().predictionSnapToPlane) {
      // Compute plane containing three neighborhood points and decide whether
      // and which prediction component should be snapped to that plane.
      const auto c01 = divExp2RoundHalfInf(c0 + c1, 1);
      predSet.snap = computeSnapPlane(b0, b1, c01, predSet.snapPlane);
    }

    if (predIndex < 0) {
      const auto ang0 = computeApproximateDiamondAngle(a0 - c0, b0 - c0);
      const auto ang1 = computeApproximateDiamondAngle(a1 - c1, b1 - c1);
      const auto ang = (ang0 + ang1) >> 2;
      shapeIndex = clamp(ang - 2, 0, 7);
      predSet.count = 4;
      predSet.isAccurate = true;
      collapsePredictors({{0, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 3}}, predSet);
    }
    return PredictionConfig::SIX_NEIGHBORS;
  } else if (p0[2] >= 0) {
    assert(p0[0] >= 0 && p0[1] >= 0);
    const auto a0 = positions[p0[0]];
    const auto b0 = positions[p0[1]];
    const auto c0 = positions[p0[2]];
    int32_t ang;
    if (predIndex < 0 || predIndex == 0) {
      if (predIndex < 0) {
        ang = computeApproximateDiamondAngle(a0 - c0, b0 - c0) >> 1;
        spredIndex = ang < 6 ? 0 : 1;
      }
      predSet.preds[0] = divExp2RoundHalfInf(
        _spredWeights[spredIndex][0] * a0 +
        _spredWeights[spredIndex][1] * b0 +
        _spredWeights[spredIndex][2] * c0, 5);
    }
    if (predIndex < 0 || predIndex == 1)
      predSet.preds[1] = a0 + b0 - c0;
    if (predIndex < 0 || predIndex == 2)
      predSet.preds[2] = b0;
    if (predIndex < 0 || predIndex == 3)
      predSet.preds[3] = reflect(a0, b0, c0);
    if (_geomCtx.geometryMeshpartInfo().predictionSnapToPlane) {
      // Compute plane containing three neighborhood points and decide whether
      // and which prediction component should be snapped to that plane.
      predSet.snap = computeSnapPlane(a0, c0, b0, predSet.snapPlane);
    }
    if (predIndex < 0) {
      shapeIndex = clamp(ang - 2, 0, 7);
      predSet.count = 4;
      collapsePredictors({{0, 1}}, predSet);
    }
    return PredictionConfig::THREE_NEIGHBORS;
  } else if (p0[1] >= 0) {
    assert(p0[0] >= 0);
    if (_geomCtx.meshFaceType() == MeshFaceType::TRIANGULAR) {
      if (predIndex < 0 || predIndex == 0)
        predSet.preds[0] =
          divExp2RoundHalfInf(positions[p0[0]] + positions[p0[1]], 1);
      if (predIndex < 0 || predIndex == 1)
        predSet.preds[1] = positions[p0[1]];
      if (predIndex < 0 || predIndex == 2)
        predSet.preds[2] = positions[p0[0]]; 
      if (predIndex < 0 || predIndex == 3) {
        predSet.count = 3;
        const auto pindex = _cachePreds.get(1);
        if (pindex != -1) {
          predSet.preds[predSet.count++] = positions[pindex];
        }
      }
    } else {
      if (predIndex < 0 || predIndex == 0)
        predSet.preds[0] = positions[p0[1]];
      if (predIndex < 0 || predIndex == 1)
        predSet.preds[1] = 
          divExp2RoundHalfInf(positions[p0[0]] + 3 * positions[p0[1]], 2);
      if (predIndex < 0 || predIndex == 2)
        predSet.preds[2] = 
          divExp2RoundHalfInf(3 * positions[p0[0]] + positions[p0[1]], 2);
      if (predIndex < 0 || predIndex == 3)
        predSet.preds[3] = positions[p0[0]];
      predSet.count = 4;
    }
    collapsePredictors({{0, 1}}, predSet);
    shapeIndex = 0;
    return PredictionConfig::TWO_NEIGHBORS;
  } else if (p0[0] >= 0) {
    predSet.count = 1;
    predSet.preds[0] = positions[p0[0]];
    const auto& cachePreds = _cachePreds;
    const int32_t selection[] = {1, 2, 3};
    for (const auto k : selection) {
      const auto pindex = cachePreds.get(k);
      if (pindex == -1) {
        break;
      }
      predSet.preds[predSet.count++] = positions[pindex];
    }
    shapeIndex = 0;
    return PredictionConfig::ONE_NEIGHBORS;
  } else {
    predSet.count = 1;
    predSet.preds[0] = std::nullopt;
    const auto& cachePreds = _cachePreds;
    const int32_t selection[] = {0, 1, 2};
    for (const auto k : selection) {
      const auto pindex = cachePreds.get(k);
      if (pindex == -1) {
        break;
      }
      predSet.preds[predSet.count++] = positions[pindex];
    }
    shapeIndex = 0;
    return PredictionConfig::ZERO_NEIGHBORS;
  }
}

GVec
GeometryLinearPredictor::quadTrominoParallelograms(
  const int32_t vertexIndex) const
{
  // Uses an L-shaped tromino of quads X on a regular quad grid to predict
  // position of vertex [t]. This prediction method assumes and exploits
  // similarities in dissymmetry in quads A, B, and C. This results in a more
  // accurate prediction, especially when vertex positions are not hindered by
  // irregular sampling or by position quantization noise.
  //
  //      |       |
  //   --(a)-----(b)--
  //      |       |              [t] - Vertex being predicted.
  //      |  A    |       |
  //   --(p)-----(o)-----(d)--   (*) - Seven vertex prediction neighborhood.
  //      |       |       |
  //      |  C    |   B   |            pred0 = [(p) (n) (o)]
  //   --[t]-----(n)-----(c)--         pred1 = [ _  (n) (d)]
  //      |       |       |            pred2 = [(a) (b) (c)]
  //
  // Get neighborhood vertex positions.
  const auto& positions = _geomCtx.positions();
  const auto pred0 = _geomCtx.vertexPredictionNeighborhood0(vertexIndex);
  const auto pred1 = _geomCtx.vertexPredictionNeighborhood1(vertexIndex);
  const auto pred2 = _geomCtx.vertexPredictionNeighborhood2(vertexIndex);
  const auto& o = positions[pred0[2]];
  const auto& p = positions[pred0[0]];
  const auto& n = positions[pred1[1]];
  const auto& d = positions[pred1[2]];
  const auto& a = positions[pred2[0]];
  const auto& b = positions[pred2[1]];
  const auto& c = positions[pred2[2]];

  // Predict known (p) from parallelogram A and compute correction.
  const auto pPred = a + o - b;
  const auto pCorr = p - pPred;

  // Predict known (n) from parallelogram B and compute correction.
  const auto nPred = c + o - d;
  const auto nCorr = n - nPred;

  // Predict [t] from parallelogram C and apply the average of two correction.
  const auto tPred = p + n - o;
  return tPred + (pCorr + nCorr) / 2;
}

GVec
GeometryLinearPredictor::hexagon(const int32_t vertexIndex) const
{
  // Uses a hexagon to predict position of vertex [t].
  //
  //
  //        \ /   \ /         F  - The final face of the polygon fan.
  //      --(d)---(c)--
  //        / \ D / \        [t] - Vertex being predicted.
  //     \ / E \ / C \ /
  //   --(e)---(o)---(b)--   (a) (b) (c) (d) (e) - Prediction neighborhood.
  //     / \ F / \ B / \
  //        \ / A \ /              pred0 = [(o) (e) (d)]
  //      --[t]---(a)--            pred1 = [ _   _   _ ]
  //        / \   / \              pred2 = [(a) (b) (c)]
  //
  // Get neighborhood vertex positions.
  const auto& positions = _geomCtx.positions();
  const auto pred0 = _geomCtx.vertexPredictionNeighborhood0(vertexIndex);
  const auto pred2 = _geomCtx.vertexPredictionNeighborhood2(vertexIndex);
  const auto& e = positions[pred0[1]];
  const auto& d = positions[pred0[2]];
  const auto& a = positions[pred2[0]];
  const auto& b = positions[pred2[1]];
  const auto& c = positions[pred2[2]];

  return c + (e - d) + (a - b);
}

bool
GeometryLinearPredictor::useHexagon(const int32_t vertexIndex) const
{
  // Check whether a hexagon is large and regular enough to make a prediction.
  //
  //
  //        \ /   \ /         F  - The final face of the polygon fan.
  //      --(d)---(c)--
  //        / \ D / \        [t] - Vertex being predicted.
  //     \ / E \ / C \ /
  //   --(e)---(o)---(b)--   (a) (b) (c) (d) (e) - Prediction neighborhood.
  //     / \ F / \ B / \
  //        \ / A \ /              pred0 = [(o) (e) (d)]
  //      --[t]---(a)--            pred1 = [ _   _   _ ]
  //        / \   / \              pred2 = [(a) (b) (c)]
  //
  // Get neighborhood vertex positions.
  const auto& positions = _geomCtx.positions();
  const auto pred0 = _geomCtx.vertexPredictionNeighborhood0(vertexIndex);
  const auto pred2 = _geomCtx.vertexPredictionNeighborhood2(vertexIndex);
  const auto& o = positions[pred0[0]];
  const auto& e = positions[pred0[1]];
  const auto& d = positions[pred0[2]];
  const auto& a = positions[pred2[0]];
  const auto& b = positions[pred2[1]];
  const auto& c = positions[pred2[2]];

  // Compute L1 norms of the known edges connected to hexagon center vertex (o).
  const int32_t oa = norm1<int32_t>(a - o);
  const int32_t ob = norm1<int32_t>(b - o);
  const int32_t oc = norm1<int32_t>(c - o);
  const int32_t od = norm1<int32_t>(d - o);
  const int32_t oe = norm1<int32_t>(e - o);

  // The center edges must be long enough on the quantization grid.
  // TODO(vytyaz): Pass this value as a parameter.
  constexpr int32_t kMinStarNorm1 = 200;
  const auto star = oa + ob + oc + od + oe;
  if (star < kMinStarNorm1) {
    return false;
  }

  // Compute L1 norms of the known edges at the perimeter of the hexagon.
  const int32_t ab = norm1<int32_t>(a - b);
  const int32_t bc = norm1<int32_t>(b - c);
  const int32_t cd = norm1<int32_t>(c - d);
  const int32_t de = norm1<int32_t>(d - e);

  // The topologically parallel edges must be not too different in length,
  // indicating that the hexagon is regular enough to carry out the prediction.
  const auto areSimilar = [](
    const int32_t e1, const int32_t e2, const int32_t e3) {
    const int32_t eMax = std::max(e1, std::max(e2, e3));
    const int32_t eMin = std::min(e1, std::min(e2, e3));
    // TODO(vytyaz): Pass these values as parameters.
    constexpr int32_t kThresholdNum = 150;
    constexpr int32_t kThresholdDen = 100;
    return kThresholdNum * eMin > kThresholdDen * eMax;
  };
  const bool isHexagonRegular =
    areSimilar(oa, od, bc) && areSimilar(ob, oe, cd) && areSimilar(oc, ab, de);
  return isHexagonRegular;
}

bool GeometryLinearPredictor::computeSnapPlane(
  const GVec& a, const GVec& b, const GVec& c, Plane3& plane) const {
  // Calculate the normal vector of the plane containing points a, b, and c.

  Vec3<int64_t> n = cross<int64_t>(b - a, c - a);
  if (n[0] == 0 && n[1] == 0 && n[2] == 0) {
    return false;
  }

  // Sort indices in ascending order of normal component absolute value.
  std::stable_sort(plane.i, plane.i + 3, [&](int j, int k) {
    return std::abs(n[j]) < std::abs(n[k]);
  });

  const int32_t l = plane.i[2];

  const auto s = std::max<int>(0, xtd::bit_width(uint64_t(std::abs(n[l]))) - 15);

  // Make sure values are large enough to yield a meaningful prediction
  if (std::abs(n[l]) < 16) {
    return false;
  }

  for (int i = 0; i < 3; i++) {
    // make sure that largest component `plane.n[l]` is positive as division
    // approximation in `snapToPlane` requires an unsigned denominator
    const auto sign = n[i] ^ n[l];
    const auto abs_val = std::abs(n[i]) >> s;
    plane.n[i] = static_cast<int16_t>(std::copysign(abs_val, sign));
  }
  plane.a = a;
  return true;
}

}  // namespace pmc
