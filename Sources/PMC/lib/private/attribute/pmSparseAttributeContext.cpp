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

#include <lib/private/attribute/pmSparseAttributeContext.hpp>

namespace pmc {

Error
SparseAttributeContext::init(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy)
{
  const auto &info = attributeMeshpart.info;
  assert(deduplicationStrategy == DeduplicationStrategy::SKIP);
  assert(!info.deduplicatedValues);
  auto status = init(info, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  const auto& buffers = attributeMeshpart.buffers;
  const auto& attributes = buffers.values;
  const auto attributeCount = vectorCount();
  const auto dim = componentsPerVector();
  for (int32_t a = 0, c = 0; a < attributeCount; ++a) {
    const auto att = attributes.vectorAtIndex<int32_t>(a);
    for (int32_t k = 0; k < dim; ++k, ++c) {
      _attributes[c] = att[k] - _origin[k];
    }
  }

  // todo: support pre-processing indices for the sparse vertexindex coder
  if (const auto indexCount = info.indexCount; indexCount) {
    const auto& reorder = [&](){
      switch (info.scope) {
        using enum AttributeScope;
        case VERTEX: return geomReordering.vertexMap();
        case FACE : return geomReordering.faceMap();
        case CORNER : return geomReordering.cornerMap();
        default: throw std::runtime_error ("unsupported scope for reordering");
      }}();

    const auto& indices = buffers.indices;
    for (int32_t i = 0; i < indexCount; ++i) {
      _indices[i] = reorder[indices.vectorAtIndex<int32_t>(i)[0]];
    }
  }

  return Error::OK;
}

Error
SparseAttributeContext::fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const
{
  auto& outValues = buffers.values;
  const auto attributeCount = vectorCount();
  const auto dim = componentsPerVector();
  const auto att0 = _origin;
  for (int32_t aindex = 0, c = 0; aindex < attributeCount; ++aindex) {
    const auto outAtt = outValues.vectorAtIndex<int32_t>(aindex);
    for (int32_t k = 0; k < dim; ++k, ++c) {
      outAtt[k] = _attributes[c] + att0[k];
    }
  }

  if (!hasExplicitIndices()) {
    return Error::OK;
  }

  const auto icount = attributeIndexCount();
  auto& outIndices = buffers.indices;
  for (int32_t i = 0; i < icount; ++i) {
    outIndices.vectorAtIndex<int32_t>(i)[0] = _indices[i];
  }

  return Error::OK;
}

int32_t SparseAttributeContext::predictionNeighborhoodInfo(
  const int32_t attrIndex,
  AttributePredictionInfo& pinfo) const
{
  pinfo.neighbs[0] = pinfo.neighbs[1] = AttributeNeighborhoodInfo();

  return 0;
}

Error SparseAttributeContext::estimateNormals(std::vector<GVec>&, bool) const
{
  assert(0);
  return Error::OK;
}


}  // namespace pmc
