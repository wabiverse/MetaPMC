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

class CornerVertexAttributeLinearPredictor : public AttributePredictor {
public:
  explicit CornerVertexAttributeLinearPredictor(const AttributeContext& attributeCtx)
    : AttributePredictor(attributeCtx)
  {}
  ~CornerVertexAttributeLinearPredictor() = default;

  PredictionConfig computePredictors(
    const int32_t attrIndex, AttributePredictorSet& predSet) const override;

protected:

  void updateSinglewayPredictionCosts(const int32_t attrIndex) override;

  void updateMultiwayPredictionCosts(const int32_t attrIndex) override;
  
  inline void reflect(
    const int32_t* const a,
    const int32_t* const b,
    const int32_t* const c,
    const int32_t dim,
    int32_t* const pred) const;

  inline void computeAttributeSums(
    const AttributePredictionInfo& pinfo,
    ASubVec& a01,
    ASubVec& b01,
    ASubVec& c01) const;
};

class CornerVertexAttributeGeometryGuidedPredictor : public CornerVertexAttributeLinearPredictor {
public:
  explicit CornerVertexAttributeGeometryGuidedPredictor(
    const AttributeContext& attributeCtx)
    : CornerVertexAttributeLinearPredictor(attributeCtx)
  {}
  ~CornerVertexAttributeGeometryGuidedPredictor() = default;

  PredictionConfig computePredictors(
    const int32_t attrIndex,
    AttributePredictorSet& predSet) const override final;
};

class CornerVertexAttributeNormalPredictor : public CornerVertexAttributeLinearPredictor {
public:
  explicit CornerVertexAttributeNormalPredictor(const AttributeContext& attributeCtx)
    : CornerVertexAttributeLinearPredictor(attributeCtx)
  {}
  ~CornerVertexAttributeNormalPredictor() = default;

  Error start(int firstComponent, int numComponents) override final
  {
    assert(firstComponent == 0);
    assert(numComponents == 3);
    // Compensate for not offsetting signed predictors
    _clip.min = _attrCtx.attributeOrigin();
    _clip.max = _attrCtx.valueMax() + _attrCtx.attributeOrigin();
    AttributePredictor::start(firstComponent, numComponents);
    return _attrCtx.estimateNormals(_predNormals, false);
  }

  PredictionConfig computePredictors(
    const int32_t attrIndex,
    AttributePredictorSet& predSet) const override final;

  bool computeResidual(
    const int32_t* const attribute,
    const std::optional<ASubVec>& predictor,
    ASubVec& residual) const override final;

  void computeAttribute(
    const std::optional<ASubVec>& predictor,
    const ASubVec& residual,
    int32_t* const attribute) const override final;

private:
  inline static void computeAttribute(
    const ASubVec& residual,
    const int32_t px,
    const int32_t py,
    const int32_t pz,
    const int32_t oneOcs,
    int32_t& x,
    int32_t& y,
    int32_t& z);

private:
  std::vector<NVec> _predNormals;  // predicted normals
};

class CornerVertexAttributeOctahedralNormalPredictor : public CornerVertexAttributeLinearPredictor {
public:
  explicit CornerVertexAttributeOctahedralNormalPredictor(
    const AttributeContext& attributeCtx)
    : CornerVertexAttributeLinearPredictor(attributeCtx)
  {}
  ~CornerVertexAttributeOctahedralNormalPredictor() = default;

  Error start(int firstComponent, int numComponents) override final
  {
    assert(firstComponent == 0);
    assert(numComponents == 3);
    // Compensate for not offsetting signed predictors
    _clip.min = -_attrCtx.oneOcs();
    _clip.max = _attrCtx.oneOcs();
    AttributePredictor::start(firstComponent, numComponents);
    return _attrCtx.estimateNormals(_predNormals, true);
  }

  inline void computeAttributeSums(
    const AttributePredictionInfo& pinfo,
    ASubVec& a01,
    ASubVec& b01,
    ASubVec& c01,
    const ASubVec& predNormal) const;

  PredictionConfig computePredictors(
    const int32_t attrIndex,
    AttributePredictorSet& predSet) const override final;

  bool computeResidual(
    const int32_t* const attribute,
    const std::optional<ASubVec>& predictor,
    ASubVec& residual) const override final;

  void computeAttribute(
    const std::optional<ASubVec>& predictor,
    const ASubVec& residual,
    int32_t* const attribute) const override final;

private:
  inline static void computeAttribute(
    const ASubVec& residual,
    const int32_t px,
    const int32_t py,
    const int32_t pz,
    const int32_t oneOcs,
    int32_t& x,
    int32_t& y,
    int32_t& z);

private:
  std::vector<NVec> _predNormals;  // predicted normals
};

}  // namespace pmc
