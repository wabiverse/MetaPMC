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
#include <lib/private/pmAdjacency.hpp>

namespace pmc {

struct CornerAttributeContext : public AttributeContext {

  using AttributeContext::init;

  Error init(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    const DeduplicationStrategy deduplicationStrategy) override final;

  Error fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const override final;

  Error fillMeshpartBuffersWithExplicitIndices(AttributeMeshpartBuffers& buffers) const;

  Error fillMeshpartBuffersWithImplicitIndices(AttributeMeshpartBuffers& buffers) const;

  Error estimateNormals(
    std::vector<NVec>& normals, const bool octahedral) const override final
  {
    assert(_geomCtx != nullptr);
    return estimateQuantizedCornerNormals(
      _geomCtx->positions(), _geomCtx->facesStartIndices(),
      _geomCtx->indices(), attributeIndices(), vectorCount(),
      false, normals, oneOcs(), octahedral);
  }

  Error
  computeCornerTable(const GeometryReorderingInfo* geomReordering = nullptr)
  {
    return AttributeContext::computeCornerTable(attributeIndices(), geomReordering);
  }

private:
  Error initWithExplicitIndices(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering);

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
};

}  // namespace pmc
