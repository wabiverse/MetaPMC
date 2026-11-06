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

namespace pmc {

class VertexAttributeContext : public AttributeContext {
  public:

  Error init(
    const AttributeMeshpartInfo& info,
    const GeometryContext& geomCtx) override final;

  Error init(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    const DeduplicationStrategy deduplicationStrategy) override final;

  Error fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const override final;
  
  int32_t predictionNeighborhoodInfo(
    const int32_t attrIndex,
    AttributePredictionInfo& pinfo) const override final;

  Error estimateNormals(
    std::vector<NVec>& normals, const bool octahedral) const override final;

  const std::vector<int32_t> & attributeToVertexMap() const { return _attributeToVertexMap; }

  std::vector<int32_t> & attributeToVertexMap() { return _attributeToVertexMap; }

  Error
  computeCornerTable(const GeometryReorderingInfo* geomReordering = nullptr);

  const std::vector<int32_t>& attributeCornerTableIndices() override {
    return _cornerTableIndices;
  }

private:

  Error initWithImplicitIndices(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering);

  Error initWithDeduplicatedImplicitIndices(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    const DeduplicationStrategy deduplicationStrategy);

  template <typename T>
  Error initWithDeduplicatedImplicitIndicesImpl(
    const ArrayBuffer& values,
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    const DeduplicationStrategy deduplicationStrategy);

  Error initWithExplicitIndices(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering);

private:
  std::vector<int32_t> _attributeToVertexMap;
  std::vector<int32_t> _cornerTableIndices;
  bool _useCornerTablePredictors {false};

};

}  // namespace pmc
