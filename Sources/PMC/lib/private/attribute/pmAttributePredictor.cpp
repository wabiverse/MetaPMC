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

#include <lib/private/attribute/pmAttributePredictor.hpp>

namespace pmc {
Error
AttributePredictor::init(
  const int32_t singlewayLog2UpdatePeriod,
  const int32_t multiwayLog2UpdatePeriod,
  const int32_t singlewayRunningWeightsLog2UpdatePeriod,
  const int32_t multiwayRunningWeightsLog2UpdatePeriod,
  const bool singlewayInitialWeightsPresent,
  const int32_t* singlewayInitialWeights,
  const bool multiwayInitialWeightsPresent,
  const int32_t* multiwayInitialWeights)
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

  _spredInfo.runningWeightsUpdatePeriod = 1
    << singlewayRunningWeightsLog2UpdatePeriod;
  _mpredInfo.runningWeightsUpdatePeriod = 1
    << multiwayRunningWeightsLog2UpdatePeriod;
  if (singlewayInitialWeightsPresent) {
    _spredInitialWeights = {
      singlewayInitialWeights[0], singlewayInitialWeights[1],
      32 - singlewayInitialWeights[0] - singlewayInitialWeights[1]};
  } else {
    _spredInitialWeights = {25, 17, -10};
  }
  if (multiwayInitialWeightsPresent) {
    _mpredInitialWeights = {
      multiwayInitialWeights[0], multiwayInitialWeights[1],
      16 - multiwayInitialWeights[0] - multiwayInitialWeights[1]};
  } else {
    _mpredInitialWeights = {1, 23, -8};
  }

  _dim = _attrCtx.attributeMeshpartInfo().componentsPerVector;
  _firstDim = 0;
  _activeDim = 0;
  _clip.min = 0;
  _clip.max = _attrCtx.valueMax();

  return Error::OK;
}

bool
AttributePredictor::shouldUpdateSinglewayPredictionWeights()
{
  if (_spredInfo.updatePeriod == 0 || _spredInfo.untilNextUpdate-- != 0) {
    return false;
  }
  _spredInfo.updatePeriod =
    std::min(_spredInfo.updatePeriod << 1, _spredInfo.updateMaxPeriod);
  _spredInfo.untilNextUpdate = _spredInfo.updatePeriod;
  return true;
}

bool
AttributePredictor::shouldUpdateMultiwayPredictionWeights()
{
  if (_mpredInfo.updatePeriod == 0 || _mpredInfo.untilNextUpdate-- != 0) {
    return false;
  }
  _mpredInfo.updatePeriod =
    std::min(_mpredInfo.updatePeriod << 1, _mpredInfo.updateMaxPeriod);
  _mpredInfo.untilNextUpdate = _mpredInfo.updatePeriod;
  return true;
}

bool
AttributePredictor::shouldUpdatePredictionWeights(
  const PredictionConfig predConfig)
{
  if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
    return shouldUpdateMultiwayPredictionWeights();
  } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
    return shouldUpdateSinglewayPredictionWeights();
  }
  return false;
}

// Used in encoding.
GVec
AttributePredictor::updatePredictionWeights(const PredictionConfig predConfig)
{
  if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
    return updateMultiwayPredictionWeights();
  } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
    return updateSinglewayPredictionWeights();
  }
  return GVec(0);
}

// Used in decoding.
void 
AttributePredictor::updatePredictionWeights(
  const GVec& predWeightsRes,
  const PredictionConfig predConfig)
{
  if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
    return updateMultiwayPredictionWeights(predWeightsRes);
  } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
    return updateSinglewayPredictionWeights(predWeightsRes);
  }
}

void
AttributePredictor::updatePredictionCosts(
  const int32_t vertexIndex,
  const PredictionConfig predConfig,
  const bool updatePredCosts)
{
  if (predConfig == PredictionConfig::SIX_NEIGHBORS && updatePredCosts) {
    updateMultiwayPredictionCosts(vertexIndex);
  } else if (
    predConfig == PredictionConfig::THREE_NEIGHBORS && updatePredCosts) {
    // For texture coordinates and normal, update costs only when singleway
    // predictor is used. For face group ids update when three neighbors 
    // configuration is used.
    updateSinglewayPredictionCosts(vertexIndex);
  }
}

GVec
AttributePredictor::updateSinglewayPredictionWeights()
{
  const auto spredWeightsRes = _spredRunningWeights - _spredWeights;
  for (int32_t i = 0; i < 2; ++i) {
    _spredRunningWeights[i] = clamp(_spredRunningWeights[i], 0, 63);
  }
  _spredRunningWeights[2] = 32 - _spredRunningWeights[0] - _spredRunningWeights[1];
  _spredWeights = _spredRunningWeights;
  return spredWeightsRes;
}

void
AttributePredictor::updateSinglewayPredictionWeights(const GVec& spredWeightsRes)
{
  _spredWeights += spredWeightsRes;
  for (int32_t i = 0; i < 2; ++i) {
    _spredWeights[i] = clamp(_spredWeights[i], 0, 63);
  }
  _spredWeights[2] = 32 - _spredWeights[0] - _spredWeights[1];
}

GVec
AttributePredictor::updateMultiwayPredictionWeights()
{
  const auto mpredWeightsRes = _mpredRunningWeights - _mpredWeights;
  for (int32_t i = 0; i < 2; ++i) {
    _mpredRunningWeights[i] = clamp(_mpredRunningWeights[i], 0, 63);
  }
  _mpredRunningWeights[2] = 16 - _mpredRunningWeights[0] - _mpredRunningWeights[1];
  _mpredWeights = _mpredRunningWeights;
  return mpredWeightsRes;
}

void
AttributePredictor::updateMultiwayPredictionWeights(const GVec& mpredWeightsRes)
{
  _mpredWeights += mpredWeightsRes;
  for (int32_t i = 0; i < 2; ++i) {
    _mpredWeights[i] = clamp(_mpredWeights[i], 0, 63);
  }
  _mpredWeights[2] = 16 - _mpredWeights[0] - _mpredWeights[1];
}

void
AttributePredictor::collapsePredictors(
  std::initializer_list<std::pair<int32_t,int32_t>> predIndices,
  AttributePredictorSet& predSet) const
{
  // Collapse predicted values into one value if there exaists a pair of equal
  // predicted values at any of the given predictor index pairs.
  for (const auto [ia,ib] : predIndices) {
    if (!predSet.preds[ia] || !predSet.preds[ib])
      continue;

    if (equalUpToDim(_dim, *predSet.preds[ia], *predSet.preds[ib])) {
      // Predicted values are the same in this predictor pair.
      predSet.preds[0] = predSet.preds[ia];
      predSet.count = 1;
      return;
    }
  }
}

}  // namespace pmc
