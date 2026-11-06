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

#include <lib/private/attribute/pmAttributeContext.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmLocalCache.hpp>

#include <algorithm>
#include <functional>
#include <initializer_list>

namespace pmc {

class AttributePredictor {
public:
  bool print {false};

  explicit AttributePredictor(const AttributeContext& attributeCtx)
    : _attrCtx(attributeCtx)
  {}
  virtual ~AttributePredictor() = default;

  Error init(
    const int32_t singlewayLog2UpdatePeriod,
    const int32_t multiwayLog2UpdatePeriod,
    const int32_t singlewayRunningWeightsLog2UpdatePeriod,
    const int32_t multiwayRunningWeightsLog2UpdatePeriod,
    const bool singlewayInitialWeightsPresent,
    const int32_t* singlewayInitialWeights,
    const bool multiwayInitialWeightsPresent,
    const int32_t* multiwayInitialWeights);

  virtual Error start(int firstComponent, int numCodedComponents)
  {
    _firstDim = firstComponent;
    _activeDim = numCodedComponents;

    _cachePreds.init(-1);

    _spredInfo.updatePeriod = _spredInfo.updateInitialPeriod;
    _mpredInfo.updatePeriod = _mpredInfo.updateInitialPeriod;
    _spredInfo.untilNextUpdate = _spredInfo.updatePeriod;
    _mpredInfo.untilNextUpdate = _mpredInfo.updatePeriod;

    std::fill(_spredCosts, _spredCosts + 9, int64_t(0));
    std::fill(_mpredCosts, _mpredCosts + 9, int64_t(0));
    _spredCounter = 0;
    _mpredCounter = 0;
    _spredWeights = _spredInitialWeights;
    _mpredWeights = _mpredInitialWeights;
    _spredRunningWeights = _spredWeights;
    _mpredRunningWeights = _mpredWeights;

    return Error::OK;
  }

  const int32_t* getAttribute(const int32_t attrIndex) const
  {
    return _attrCtx.attribute(attrIndex) + _firstDim;
  }

  virtual PredictionConfig computePredictors(
    const int32_t attrIndex,
    AttributePredictorSet& predSet) const = 0;

  virtual bool computeResidual(
    const int32_t* const attribute,
    const std::optional<ASubVec>& predictor,
    ASubVec& residual) const
  {
    assert(attribute != nullptr);

    for (int32_t k = 0; k < _activeDim; ++k) {
      residual[k] =
        attribute[_firstDim + k] - predictor.value_or(ASubVec())[k];
    }
    return !predictor.has_value();
  }

  virtual void computeAttribute(
    const std::optional<ASubVec>& predictor,
    const ASubVec& residual,
    int32_t* const attribute) const
  {
    assert(attribute != nullptr);
    for (int32_t k = 0; k < _activeDim; ++k) {
      attribute[k + _firstDim] =
        predictor.value_or(ASubVec())[k] + residual[k];
    }
  }

  void clampPrediction(std::optional<ASubVec>& pred) const
  {
    if (pred.has_value())
      clampValue0(pred->data());
  }

  void clampValue0(int32_t* const value) const
  {
    for (int32_t k = 0; k < _activeDim; ++k) {
      auto& val = value[k];
      val = clamp(val, _clip.min[_firstDim + k], _clip.max[_firstDim + k]);
    }
  }

  void clampValue(int32_t* const value) const
  {
    clampValue0(value + _firstDim);
  }

  bool shouldUpdatePredictionWeights(const PredictionConfig predConfig);

  GVec updatePredictionWeights(const PredictionConfig predConfig);

  void updatePredictionWeights(
    const GVec& predWeightsRes,
    const PredictionConfig predConfig);

  void updatePredictionCosts(
    const int32_t attrIndex,
    const PredictionConfig predConfig,
    const bool updatePredCosts = true);

  void addToPredictorsCache(const int32_t attrIndex)
  {
    _cachePreds.push(attrIndex);
  }

  int32_t activeComponentsPerVector() const { return _activeDim; }
  int32_t firstDim() const { return _firstDim; }

protected:
  bool shouldUpdateSinglewayPredictionWeights();

  bool shouldUpdateMultiwayPredictionWeights();

  GVec updateSinglewayPredictionWeights();

  GVec updateMultiwayPredictionWeights();

  void updateSinglewayPredictionWeights(const GVec& spredWeightsRes);

  void updateMultiwayPredictionWeights(const GVec& mpredWeightsRes);

  virtual void updateSinglewayPredictionCosts(const int32_t attrIndex) = 0;

  virtual void updateMultiwayPredictionCosts(const int32_t attrIndex) = 0;

  void collapsePredictors(
    std::initializer_list<std::pair<int32_t,int32_t>> predIndices,
    AttributePredictorSet& predSet) const;

protected:
  struct PredictionInfo {
    int32_t updateInitialPeriod {0};
    int32_t updateMaxPeriod {0};
    int32_t updatePeriod {0};
    int32_t untilNextUpdate {0};
    int32_t runningWeightsUpdatePeriod {0};
  };

  const AttributeContext& _attrCtx;
  LocalCache<3> _cachePreds;
  PredictionInfo _spredInfo;
  PredictionInfo _mpredInfo;
  int32_t _dim;
  int32_t _firstDim;
  int32_t _activeDim;
  ABox _clip;

  GVec _spredWeights, _spredInitialWeights, _spredRunningWeights;
  GVec _mpredWeights, _mpredInitialWeights, _mpredRunningWeights;
  int64_t _spredCosts[9];
  int32_t _spredCounter;
  int64_t _mpredCosts[9];
  int32_t _mpredCounter;
};

}  // namespace pmc
