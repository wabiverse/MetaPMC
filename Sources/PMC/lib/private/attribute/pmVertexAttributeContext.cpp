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

#include <lib/private/attribute/pmVertexAttributeContext.hpp>

#include <unordered_map>

namespace pmc {

Error
VertexAttributeContext::init(
    const AttributeMeshpartInfo& info,
    const GeometryContext& geomCtx) {
  auto status = AttributeContext::init(info, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  _attributeToVertexMap.assign(vectorCount(), -1);

  return Error::OK;
}

Error
VertexAttributeContext::init(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy)
{
  const auto &info = attributeMeshpart.info;
  if (info.explicitIndices) {
    return initWithExplicitIndices(attributeMeshpart, geomCtx, geomReordering);
  }

  return deduplicationStrategy == DeduplicationStrategy::SKIP
      ? initWithImplicitIndices(attributeMeshpart, geomCtx, geomReordering)
      : initWithDeduplicatedImplicitIndices(
            attributeMeshpart, geomCtx, geomReordering, deduplicationStrategy);
}

Error
VertexAttributeContext::initWithImplicitIndices(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering)
{
  const auto &info = attributeMeshpart.info;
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

  const auto vertexCount = geomCtx.reconVertexCount();
  for(int32_t v = 0; v < vertexCount; ++v) {
    _indices[v] = v;
  }
  _attributeToVertexMap = _indices;

  return Error::OK;
}

template <typename T>
Error
VertexAttributeContext::initWithDeduplicatedImplicitIndicesImpl(
  const ArrayBuffer& values,
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy)
{
  const auto &info0 = attributeMeshpart.info;
  const auto attributeCount0 = info0.vectorCount;
  const auto ccount = info0.componentsPerVector;

  const std::vector<int32_t>& geomIndices = geomCtx.indices();
  const std::vector<int32_t>& dedupGeomIndices = geomCtx.deduplicatedIndices();

  const bool isStrategyManifold =
    deduplicationStrategy == DeduplicationStrategy::MANIFOLD
    || deduplicationStrategy == DeduplicationStrategy::UNQUANTIZED_MANIFOLD;

  if (isStrategyManifold && dedupGeomIndices.empty()) {
    // No deduplication when the attribute connectivity needs to stay manifold and when the
    // underlying geometry wasn't deduplicated.
    _meshpartInfo.deduplicatedValues = 0;
    return Error::OK;
  }

  std::vector<int32_t> attribToVertex;
  if (isStrategyManifold) {
    attribToVertex.resize(attributeCount0, -1);
    for (int32_t i = 0; i < geomIndices.size(); ++i) {
      attribToVertex[geomIndices[i]] = dedupGeomIndices[i];
    }
  }

  struct Attribute {
    const T* vec;
    int32_t vertexIndex = -1;
  };

  const auto hashFunc = [&](Attribute a) {
    auto seed = std::hash<T>()(a.vec[0]);
    for (int32_t i = 1; i < ccount; ++i) {
      seed ^= std::hash<T>()(a.vec[i]) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
    if (a.vertexIndex >= 0) {
      seed ^= std::hash<T>()(a.vertexIndex) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
    return seed;
  };

  auto compareFunc = [&](const Attribute lhs, const Attribute rhs) {
    if (lhs.vertexIndex != rhs.vertexIndex) {
      return false;
    }
    for (int32_t i = 0; i < ccount; ++i) {
      if (lhs.vec[i] != rhs.vec[i]) {
        return false;
      }
    }
    return true;
  };

  const auto& buffers0 = attributeMeshpart.buffers;
  const auto& attributes0 = values;
  std::unordered_map<
      Attribute,
      int32_t,
      decltype(hashFunc),
      decltype(compareFunc)> uniqueAttributes(attributeCount0, hashFunc, compareFunc);

  _indices.resize(attributeCount0);
  for (int32_t a = 0, vcounter = 0; a < attributeCount0; ++a) {
    const auto vec = attributes0.vectorAtIndex<T>(a);
    Attribute att;
    att.vec = vec;
    att.vertexIndex = 0;
    if (isStrategyManifold) {
      att.vertexIndex = attribToVertex[a];
    }
    const auto it = uniqueAttributes.find(att);
    if (it == uniqueAttributes.end()) { // new attribute
      uniqueAttributes[att] = a;
      _indices[a] = vcounter++;
    } else {
      assert(it->second >= 0 && it->second < attributeCount0);
      assert(_indices[it->second] >= 0 &&
             _indices[it->second] < vcounter);
      _indices[a] = _indices[it->second];
    }
  }

  const auto attributeCount1 = int32_t(uniqueAttributes.size());
  assert(attributeCount1 >= 0 && attributeCount1 <= attributeCount0);
  if (deduplicationStrategy == DeduplicationStrategy::ADAPTIVE) {
    if (attributeCount1 * 100 > attributeCount0 * 80) {
      // Revert deduplication.
      _indices.clear();
      _meshpartInfo.deduplicatedValues = 0;
      return Error::OK;
    }
  }
  auto info1 = info0;
  info1.vectorCount = attributeCount1;
  info1.indexCount = geomCtx.reconVertexCount();
  info1.deduplicatedValues = true;

  auto status = init(info1, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  for(const auto & it : uniqueAttributes) {
    const int32_t* vec;
    assert(it.second >= 0 && it.second < attributeCount0);
    const auto aindex = _indices[it.second];
    assert(aindex >= 0 && aindex < attributeCount1);
    const auto shift = aindex * ccount;
    if constexpr (std::is_same_v<T, int32_t>) {
      vec = it.first.vec;
    } else {
      vec = buffers0.values.vectorAtIndex<int32_t>(it.second);
    }
    for (int32_t c = 0; c < ccount; ++c) {
      _attributes[shift + c] = vec[c] - _origin[c];
    }
  }

  const auto vertexCount = geomCtx.reconVertexCount();
  const auto& ivmap = geomReordering.inverseVertexMap();
  for(int32_t v = 0; v < vertexCount; ++v) {
    const auto vindex = ivmap[v];
    assert(vindex >= 0 && vindex < vertexCount);
    const auto aindex = _indices[vindex];
    assert(aindex >= 0 && aindex < attributeCount1);
    if (_attributeToVertexMap[aindex] == -1) {
      _attributeToVertexMap[aindex] = vindex;
    }
  }

  return Error::OK;
}

Error
VertexAttributeContext::initWithDeduplicatedImplicitIndices(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy)
{
  Error ret;
  if (attributeMeshpart.buffers.unquantizedValues.data != nullptr) {
    ret = initWithDeduplicatedImplicitIndicesImpl<double>(
      attributeMeshpart.buffers.unquantizedValues,
      attributeMeshpart,
      geomCtx,
      geomReordering,
      deduplicationStrategy);
  } else {
    ret = initWithDeduplicatedImplicitIndicesImpl<int32_t>(
      attributeMeshpart.buffers.values,
      attributeMeshpart,
      geomCtx,
      geomReordering,
      deduplicationStrategy);
  }
  if (ret != Error::OK) {
    return ret;
  }
  // If deduplication wasn't applied, revert back to implicit indices.
  if (!hasDeduplicatedValues()) {
    return initWithImplicitIndices(attributeMeshpart, geomCtx, geomReordering);
  }
  return Error::OK;
}

Error
VertexAttributeContext::initWithExplicitIndices(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering)
{
  const auto deduplicateAttributeValues = false;
  const auto &info = attributeMeshpart.info;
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

  const auto vertexCount = geomCtx.reconVertexCount();
  const auto& indices = buffers.indices;
  const auto& ivmap = geomReordering.inverseVertexMap();
  for(int32_t v = 0; v < vertexCount; ++v) {
    const auto vindex = ivmap[v];
    assert(vindex >= 0 && vindex < vertexCount);
    const auto aindex = indices.vectorAtIndex<int32_t>(vindex)[0];
    assert(aindex >= 0 && aindex < attributeCount);
    _indices[vindex] = aindex;
    if (_attributeToVertexMap[aindex] == -1) {
      _attributeToVertexMap[aindex] = vindex;
    }
  }

  return Error::OK;
}

Error
VertexAttributeContext::fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const
{
  auto& outValues = buffers.values;
  const auto attributeCount = vectorCount();
  const auto dim = componentsPerVector();
  const auto att0 = _origin;
  
  if (hasDeduplicatedValues()) {
    const auto vertexCount = AttributeContext::vertexCount();
    for (int32_t vindex = 0; vindex < vertexCount; ++vindex) {
      const auto aindex = _indices[vindex];
      assert(aindex >= 0 && aindex < attributeCount);
      const auto outAtt = outValues.vectorAtIndex<int32_t>(vindex);
      const auto shift = aindex * dim;
      for (int32_t k = 0; k < dim; ++k) {
        outAtt[k] = _attributes[shift + k] + att0[k];
      }
    }

  } else {

    for (int32_t aindex = 0, c = 0; aindex < attributeCount; ++aindex) {
      const auto outAtt = outValues.vectorAtIndex<int32_t>(aindex);
      for (int32_t k = 0; k < dim; ++k, ++c) {
        outAtt[k] = _attributes[c] + att0[k];
      }
    }

  }


  if (!hasExplicitIndices()) {
    return Error::OK;
  }

  assert(attributeIndexCount() == vertexCount());
  const auto icount = attributeIndexCount();
  auto& outIndices = buffers.indices;
  for (int32_t i = 0; i < icount; ++i) {
    outIndices.vectorAtIndex<int32_t>(i)[0] = _indices[i];
  }

  return Error::OK;
}

int32_t VertexAttributeContext::predictionNeighborhoodInfo(
  const int32_t attrIndex,
  AttributePredictionInfo& pinfo) const
{
  if (_useCornerTablePredictors) {
    return AttributeContext::predictionNeighborhoodInfo(attrIndex, pinfo);
  }
  assert(_geomCtx != nullptr);
  const auto vertexIndex = _attributeToVertexMap[attrIndex];
  auto& neigh0 = pinfo.neighbs[0];
  auto& neigh1 = pinfo.neighbs[1];
  if (vertexIndex == -1) {
    neigh0.apred = neigh0.gpred = Vec3<int32_t>(-1);
    neigh1.apred = neigh1.gpred = Vec3<int32_t>(-1);
    neigh0.gindex = -1;
    return 0;
  }

  neigh0.gpred = _geomCtx->vertexPredictionNeighborhood0(vertexIndex);
  neigh1.gpred = _geomCtx->vertexPredictionNeighborhood1(vertexIndex);
  for(int32_t k = 0; k < 3; ++k) {
    neigh0.apred[k] = neigh0.gpred[k] >= 0 ? _indices[neigh0.gpred[k]] : -1;
    neigh1.apred[k] = neigh1.gpred[k] >= 0 ? _indices[neigh1.gpred[k]] : -1;
  }
  neigh0.gindex = neigh1.gindex = vertexIndex;
  return _geomCtx->vertexPredInfo(vertexIndex);
}

Error
VertexAttributeContext::estimateNormals(
  std::vector<NVec>& normals, const bool octahedral) const
{
  assert(_geomCtx != nullptr);

  if (!hasExplicitIndices()) {
    estimateQuantizedVertexNormals(
      _geomCtx->positions(), _geomCtx->facesStartIndices(),
      _geomCtx->indices(), normals, oneOcs(), octahedral);
  }

  return estimateQuantizedCornerNormals(
    _geomCtx->positions(), _geomCtx->facesStartIndices(),
    _geomCtx->indices(), attributeIndices(), vectorCount(),
    true, normals, oneOcs(), octahedral);
}

Error
VertexAttributeContext::computeCornerTable(
  const GeometryReorderingInfo* geomReordering)
{
  _useCornerTablePredictors = true;
  if (hasExplicitIndices() || hasDeduplicatedValues()) {
    const auto& vertexToAttribute = attributeIndices();
    const auto& vertexIndices = _geomCtx->indices();
    _cornerTableIndices.resize(_geomCtx->codedIndexCount());
    for (int32_t i = 0; i < _cornerTableIndices.size(); ++i) {
      _cornerTableIndices[i] = vertexToAttribute[vertexIndices[i]];
    }
    return AttributeContext::computeCornerTable(
      _cornerTableIndices, geomReordering);
  }
  _cornerTableIndices = _geomCtx->indices();
  _cornerTable = &_geomCtx->cornerTable();
  return Error::OK;
}

}  // namespace pmc
