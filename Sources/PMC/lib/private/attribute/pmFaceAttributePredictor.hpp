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

#include <lib/private/attribute/pmAttributePredictor.hpp>

namespace pmc {

class FaceAttributeLinearPredictor : public AttributePredictor {
public:
  explicit FaceAttributeLinearPredictor(const AttributeContext& attributeCtx)
    : AttributePredictor(attributeCtx)
  {}
  ~FaceAttributeLinearPredictor() = default;

  PredictionConfig computePredictors(
    const int32_t attrIndex, AttributePredictorSet& predSet) const override;

protected:
  void updateSinglewayPredictionCosts(const int32_t attrIndex) override;

  void updateMultiwayPredictionCosts(const int32_t attrIndex) override;
};

class FaceAttributeGeometryGuidedPredictor : public FaceAttributeLinearPredictor {
public:
  explicit FaceAttributeGeometryGuidedPredictor(
    const AttributeContext& attributeCtx)
    : FaceAttributeLinearPredictor(attributeCtx)
  {}
  ~FaceAttributeGeometryGuidedPredictor() = default;

  PredictionConfig computePredictors(
    const int32_t attrIndex,
    AttributePredictorSet& predSet) const override final;
};

}  // namespace pmc

