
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

#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmLocalCache.hpp>

#include <algorithm>
#include <functional>
#include <initializer_list>

namespace pmc {

class GeometryBasePredictor {
public:
  explicit GeometryBasePredictor(GeometryContext& geometryCtx)
    : _geomCtx(geometryCtx)
  {}
  virtual ~GeometryBasePredictor() = default;

  virtual Error init(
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
    const int32_t ccCount);

  // predIndex = -1 means computing predictors for
  // vertices of non-repeated CCs or first repeated CCs,
  // and in this case, ccIndex = 0.
  // predIndex >= 0 means computing predictors for
  // vertices of non-first repeated CCs, and in this case,
  // ccIndex > 0 is the index of the non-first repeated CC.
  virtual PredictionConfig computePredictors(
    const int32_t vertexIndex,
    int32_t& shapeIndex,
    int32_t& spredIndex,
    GeometryPredictorSet& predSet,
    const int32_t predIndex = -1,
    const int32_t ccIndex = 0) const = 0;

  virtual bool computeResidual(
    const GVec& position,
    const std::optional<GVec>& predictor,
    GVec& residual) const
  {
    residual = position - predictor.value_or(GVec());
    return !predictor.has_value();
  }

  virtual void computePosition(
    const std::optional<GVec>& predictor,
    const GVec& residual,
    GVec& position) const
  {
    position = predictor.value_or(GVec()) + residual;
  }

  void clampValue(GVec& pred) const
  {
    for (int32_t k = 0; k < 3; ++k)
      pred[k] = clamp(pred[k], _clip.min[k], _clip.max[k]);
  }

  void clampPrediction(std::optional<GVec>& pred) const
  {
    if (pred.has_value())
      clampValue(*pred);
  }

  void clampPredictors(GeometryPredictorSet& predSet) const
  {
    for (int i = 0; i < predSet.count; i++) {
      clampPrediction(predSet.preds[i]);
    }
  }

  void updatePredictionCosts(
    const int32_t vertexIndex,
    const PredictionConfig predConfig,
    const int32_t spredIndex,
    const int32_t predIndex)
  {
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      const auto& predInfo = _geomCtx.vertexPredInfo(vertexIndex);
      if (predIndex == 0 && predInfo != 3) {
        // above if condition evaluates to true only when vertex being encoded
        // is predicted using the multiway predictor 
        updateMultiwayPredictionCosts(vertexIndex);
      }
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      const auto& predInfo = _geomCtx.vertexPredInfo(vertexIndex);
      if ((predInfo == 0 && predIndex == 0) || 
        (predInfo > 0 && predIndex == 1)) {
        // above if condition evaluates to true only when vertex being encoded
        // is predicted using the singleway predictor 
        updateSinglewayPredictionCosts(vertexIndex, spredIndex);
      }
    }
  }

  bool shouldUpdatePredictionWeights(const PredictionConfig predConfig)
  {
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      return shouldUpdateMultiwayPredictionWeights();
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      return shouldUpdateSinglewayPredictionWeights();
    }
    return false;
  }

  // Used in encoding.
  std::array<GVec, 2> 
  updatePredictionWeights(const PredictionConfig predConfig)
  {
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      return {updateMultiwayPredictionWeights(), GVec{0}};
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      return updateSinglewayPredictionWeights();
    }
    return {GVec(0), GVec{0}};
  }

  // Used in decoding.
  void updatePredictionWeights(
    const PredictionConfig predConfig,
    const std::array<GVec, 2>& predWeightsRes)
  {
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      updateMultiwayPredictionWeights(predWeightsRes[0]);
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      updateSinglewayPredictionWeights(predWeightsRes);
    }
  }

  void setPredictionRefinementMode(const int32_t ccIndex)
  {
    predRefiMode[ccIndex] =
      translationRefinementCost(ccIndex) < _transRefiThreshold;
  }

  void addToPredictorsCache(const int32_t vertexIndex)
  {
    _cachePreds.push(vertexIndex);
  }

  bool shouldUsePredictionRefinement(const GVec& residual)
  {
    return norm1<int32_t>(residual) > _predRefiThreshold;
  }

  virtual void updateTranslationRefinementCost(
    const GVec& residual,
    const int32_t ccIndex) = 0;

  void snapToPlane(const Plane3& plane, const GVec& actual, GVec& pred) const
  {
    // Get plane data.
    const auto& i = plane.i;
    const auto& n = plane.n;
    const auto& a = plane.a;

    const int j = i[0];
    const int k = i[1];
    const int l = i[2];

    // Get reordered normal and point components.
    const auto nx = n[j];
    const auto ny = n[k];
    const auto nz = n[l];
    const int32_t x = actual[j];
    const int32_t y = actual[k];
    const int32_t ax = a[j];
    const int32_t ay = a[k];
    const int32_t az = a[l];

    // Snap point to plane (update reordered z) using the plane equation.
    const auto num = nx * (x - ax) + ny * (y - ay);
    const auto den = nz;
    assert(den > 0);
    ApproximateDivider div;
    const auto z = az - divExp2RoundHalfInf(div(num, den), div.kLgOne);
    pred[i[2]] = static_cast<int32_t>(z);
  }

private:
  bool shouldUpdateSinglewayPredictionWeights()
  {
    if (_spredInfo.updatePeriod == 0 || _spredInfo.untilNextUpdate-- != 0) {
      return false;
    }
    _spredInfo.updatePeriod =
      std::min(_spredInfo.updatePeriod << 1, _spredInfo.updateMaxPeriod);
    _spredInfo.untilNextUpdate = _spredInfo.updatePeriod;
    return true;
  }

  bool shouldUpdateMultiwayPredictionWeights()
  {
    if (_mpredInfo.updatePeriod == 0 || _mpredInfo.untilNextUpdate-- != 0) {
      return false;
    }
    _mpredInfo.updatePeriod =
      std::min(_mpredInfo.updatePeriod << 1, _mpredInfo.updateMaxPeriod);
    _mpredInfo.untilNextUpdate = _mpredInfo.updatePeriod;
    return true;
  }

protected:
  virtual std::array<GVec, 2> updateSinglewayPredictionWeights() = 0;

  virtual void updateSinglewayPredictionWeights(
    const std::array<GVec, 2>& spredWeightsRes) = 0;

  virtual GVec updateMultiwayPredictionWeights() = 0;

  virtual void updateMultiwayPredictionWeights(
    const GVec& mpredWeightsRes) = 0;

  virtual void updateSinglewayPredictionCosts(
    const int32_t vertexIndex, const int32_t spredIndex) = 0;

  virtual void updateMultiwayPredictionCosts(const int32_t vertexIndex) = 0;

  virtual int64_t translationRefinementCost(const int32_t ccIndex) = 0;

  void collapsePredictors(
    std::initializer_list<std::pair<int32_t,int32_t>> predIndices,
    GeometryPredictorSet& predSet) const;

private:
  struct PredictionInfo {
    int32_t updateInitialPeriod {0};
    int32_t updateMaxPeriod {0};
    int32_t updatePeriod {0};
    int32_t untilNextUpdate {0};
    int32_t runningWeightsUpdatePeriod {0};
  };

protected:
  GeometryContext& _geomCtx;
  PredictionInfo _spredInfo;
  PredictionInfo _mpredInfo;
  int32_t _predRefiThreshold;
  int32_t _transRefiThreshold;
  // For slices of repeated CCs, _cachePreds.size() = CC count.
  // For slices of non-repeated CCs, _cachePreds.size() = 1.
  LocalCache<2> _cachePreds;
  GBox _clip;

public:
  int32_t transRefiUpdateCount;
  int32_t transRefiUpdateCounter;
  // predRefiMode[i] = 0 (rotation refinement) or 1 (translation refinement)
  std::vector<uint8_t> predRefiMode;
};

class GeometryLinearPredictor : public GeometryBasePredictor {
public:
  explicit GeometryLinearPredictor(GeometryContext& geometryCtx)
    : GeometryBasePredictor(geometryCtx)
  {}

  Error init(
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
    const int32_t ccCount) override final
  {
    if (singlewayInitialWeightsPresent) {
      GVec spredWeights = {singlewayInitialWeights[0],
                           singlewayInitialWeights[1],
                           32 - singlewayInitialWeights[0]
                              - singlewayInitialWeights[1]};
      _spredWeights = {spredWeights, spredWeights};
    } else {
      _spredWeights = {GVec{16, 32, -16}, GVec{16, 32, -16}};
    }
    if (multiwayInitialWeightsPresent) {
      _mpredWeights = {multiwayInitialWeights[0],
                       multiwayInitialWeights[1],
                       16 - multiwayInitialWeights[0]
                          - multiwayInitialWeights[1]};
    } else {
      _mpredWeights = {6, 21, -11};
    }
    _spredRunningWeights = _spredWeights;
    _mpredRunningWeights = _mpredWeights;
    for (int32_t i = 0; i < 2; ++i) {
      std::fill(_spredCosts[i], _spredCosts[i] + 9, int64_t(0));
    }
    std::fill(_spredCounter, _spredCounter + 2, int32_t(0));
    std::fill(_mpredCosts, _mpredCosts + 9, int64_t(0));
    _mpredCounter = 0;
    _transRefiCosts.resize(ccCount, 0);
    return GeometryBasePredictor::init(
      singlewayLog2UpdatePeriod, multiwayLog2UpdatePeriod,
      singlewayRunningWeightsLog2UpdatePeriod,
      multiwayRunningWeightsLog2UpdatePeriod,
      singlewayInitialWeightsPresent,
      singlewayInitialWeights,
      multiwayInitialWeightsPresent,
      multiwayInitialWeights,
      predictionRefinementLog2Threshold,
      translationRefinementLog2Threshold,
      translationRefinementCostLog2UpdateCount,
      ccCount);
  }

  std::array<GVec, 2> updateSinglewayPredictionWeights() override final
  {
    std::array<GVec, 2> spredWeightsRes;
    for (int32_t i = 0; i < 2; ++i) {
      spredWeightsRes[i] = _spredRunningWeights[i] - _spredWeights[i];
      for (int32_t j = 0; j < 2; ++j) {
        _spredRunningWeights[i][j] = clamp(_spredRunningWeights[i][j], 0, 63);
      }
      _spredRunningWeights[i][2] = 32 - _spredRunningWeights[i][0] - _spredRunningWeights[i][1];
      _spredWeights[i] = _spredRunningWeights[i];
    }
    return spredWeightsRes;
  }

  void updateSinglewayPredictionWeights(
    const std::array<GVec, 2>& spredWeightsRes) override final
  {
    for (int32_t i = 0; i < 2; ++i) {
      _spredWeights[i] += spredWeightsRes[i];
      for (int32_t j = 0; j < 2; ++j) {
        _spredWeights[i][j] = clamp(_spredWeights[i][j], 0, 63);
      }
      _spredWeights[i][2] = 32 - _spredWeights[i][0] - _spredWeights[i][1];
    }
  }

  GVec updateMultiwayPredictionWeights() override final
  {
    GVec mpredWeightsRes;
    mpredWeightsRes = _mpredRunningWeights - _mpredWeights;
    for (int32_t i = 0; i < 2; ++i) {
      _mpredRunningWeights[i] = clamp(_mpredRunningWeights[i], 0, 63);
    }
    _mpredRunningWeights[2] = 16 - _mpredRunningWeights[0] - _mpredRunningWeights[1];
    _mpredWeights = _mpredRunningWeights;
    return mpredWeightsRes;
  }

  void updateMultiwayPredictionWeights(
    const GVec& mpredWeightsRes) override final
  {
    _mpredWeights += mpredWeightsRes;
    for (int32_t i = 0; i < 2; ++i) {
      _mpredWeights[i] = clamp(_mpredWeights[i], 0, 63);
    }
    _mpredWeights[2] = 16 - _mpredWeights[0] - _mpredWeights[1];
  }

  void updateSinglewayPredictionCosts(
    const int32_t vertexIndex, const int32_t spredIndex) override final;

  void updateMultiwayPredictionCosts(
    const int32_t vertexIndex) override final;

  void updateTranslationRefinementCost(
    const GVec& residual,
    const int32_t ccIndex) override final
  {
    _transRefiCosts[ccIndex] += norm1<int64_t>(residual);
  }

  int64_t translationRefinementCost(const int32_t ccIndex) override final
  {
    return _transRefiCosts[ccIndex];
  }

  PredictionConfig computePredictors(
    const int32_t vertexIndex,
    int32_t& shapeIndex,
    int32_t& spredIndex,
    GeometryPredictorSet& predSet,
    const int32_t predIndex = -1,
    const int32_t ccIndex = 0) const override final;

private:
  std::array<GVec, 2> _spredWeights, _spredRunningWeights;
  GVec _mpredWeights, _mpredRunningWeights;
  int64_t _spredCosts[2][9];
  int32_t _spredCounter[2];
  int64_t _mpredCosts[9];
  int32_t _mpredCounter;
  std::vector<int64_t> _transRefiCosts;

  GVec reflect(const GVec& a, const GVec& b, const GVec& c) const;
  GVec quadTrominoParallelograms(const int32_t vertexIndex) const;
  GVec hexagon(const int32_t vertexIndex) const;
  bool useHexagon(const int32_t vertexIndex) const;
  bool computeSnapPlane(
    const GVec& a, const GVec& b, const GVec& c, Plane3& plane) const;
};

}  // namespace pmc
