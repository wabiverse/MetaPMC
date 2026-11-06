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

#include <lib/private/attribute/pmCornerAttributeContext.hpp>

#include <unordered_map>

#include <lib/private/pmConnectivityRegularizer.hpp>

namespace pmc {

Error
CornerAttributeContext::init(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy)
{
  const auto &info = attributeMeshpart.info;
  if (info.explicitIndices) {
    return initWithExplicitIndices(
        attributeMeshpart, geomCtx, geomReordering);
  }

  return deduplicationStrategy == DeduplicationStrategy::SKIP
      ? initWithImplicitIndices(
            attributeMeshpart, geomCtx, geomReordering)
      : initWithDeduplicatedImplicitIndices(
            attributeMeshpart, geomCtx, geomReordering, deduplicationStrategy);
}

Error
CornerAttributeContext::initWithExplicitIndices(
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
  const auto vcount = vectorCount();
  const auto ccount = componentsPerVector();
  for (int32_t a = 0, c = 0; a < vcount; ++a) {
    const auto att = attributes.vectorAtIndex<int32_t>(a);
    for (int32_t k = 0; k < ccount; ++k, ++c) {
      _attributes[c] = att[k] - _origin[k];
    }
  }

  const auto& facesRotations = geomReordering.faceIndicesRotations();
  const auto indices = attributeMeshpart.buffers.indices;
  if (!geomCtx.connectivityRegularized()) {
    // Create attribute indices with face rotations consistent with geometry.
    const auto reconFaceCount = geomCtx.reconFaceCount();
    const auto& facesStartIndices = geomCtx.facesStartIndices();
    for (int32_t findex = 0; findex < reconFaceCount; ++findex) {
      const auto rot = facesRotations[findex];
      const auto k0 = facesStartIndices[findex];
      const auto k1 = facesStartIndices[findex + 1];
      const auto faceDegree = k1 - k0;
      for (int32_t k = k0; k < k1; ++k) {
        int32_t index = k0 + (k - k0 + rot) % faceDegree;
        _indices[k] = indices.vectorAtIndex<int32_t>(index)[0];
      }
    }
  } else {
    // Create attribute indices without face rotations.
    const auto reconFaceCount = geomCtx.reconFaceCount();
    const auto& facesStartIndices0 = geomCtx.originalFacesStartIndices();
    _indices.resize(geomCtx.reconIndexCount());
    for (int32_t findex = 0; findex < reconFaceCount; ++findex) {
      const auto k0 = facesStartIndices0[findex];
      const auto k1 = facesStartIndices0[findex + 1];
      for (int32_t k = k0; k < k1; ++k) {
        int32_t index = k;
        _indices[k] = indices.vectorAtIndex<int32_t>(index)[0];
      }
    }

    // Apply connectivity regularization consistent with geometry.
    const auto ret = ConnectivityRegularizer::doRegularization(geomCtx, *this);
    if (ret != Error::OK) {
      return ret;
    }

    // Apply face rotations consistent with geometry.
    std::vector<int32_t> faceVertices;
    const auto codedFaceCount = geomCtx.codedFaceCount();
    const auto& facesStartIndices1 = geomCtx.facesStartIndices();
    for (int32_t findex = 0; findex < codedFaceCount; ++findex) {
      const auto rot = facesRotations[findex];
      if (rot) {
        const auto k0 = facesStartIndices1[findex];
        const auto k1 = facesStartIndices1[findex + 1];
        const auto faceDegree = k1 - k0;
        faceVertices.resize(faceDegree);
        for (int32_t index = 0; index < faceDegree; ++index) {
          faceVertices[index] = _indices[k0 + (index + rot) % faceDegree];
        }
        std::copy(
          faceVertices.begin(), faceVertices.end(), _indices.begin() + k0);
      }
    }
  }

  return Error::OK;
}

Error
CornerAttributeContext::initWithImplicitIndices(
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
  const auto vcount = vectorCount();
  const auto ccount = componentsPerVector();
  for (int32_t a = 0, c = 0; a < vcount; ++a) {
    const auto att = attributes.vectorAtIndex<int32_t>(a);
    for (int32_t k = 0; k < ccount; ++k, ++c) {
      _attributes[c] = att[k] - _origin[k];
    }
  }

  const auto fcount = geomCtx.codedFaceCount();
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto& facesRotations = geomReordering.faceIndicesRotations();
  for (int32_t findex = 0; findex < fcount; ++findex) {
    const auto rot = facesRotations[findex];
    const auto k0 = facesStartIndices[findex];
    const auto k1 = facesStartIndices[findex + 1];
    const auto faceDegree = k1 - k0;
    for (int32_t k = k0; k < k1; ++k) {
      int32_t index = k0 + (k - k0 + rot) % faceDegree;
      _indices[k] = index;
    }
  }

  return Error::OK;
}

template <typename T>
Error
CornerAttributeContext::initWithDeduplicatedImplicitIndicesImpl(
  const ArrayBuffer& values,
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy
  )
{
  const auto &info0 = attributeMeshpart.info;
  const auto vcount0 = info0.vectorCount;
  const auto ccount = info0.componentsPerVector;

  const auto hashFunc = [&](const T * const vec) {
    auto seed = std::hash<T>()(vec[0]);
    for (int32_t i = 1; i < ccount; ++i) {
      seed ^= std::hash<T>()(vec[i]) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
    return seed;
  };

  auto compareFunc = [&](const T * const lhs, const T * const rhs) {
    for (int32_t i = 0; i < ccount; ++i) {
      if (lhs[i] != rhs[i]) {
        return false;
      }
    }
    return true;
  };

  const auto& buffers0 = attributeMeshpart.buffers;
  const auto& attributes0 = values;
  std::unordered_map<
      const T * const, 
      int32_t,
      decltype(hashFunc),
      decltype(compareFunc)> uniqueAttributes(vcount0, hashFunc, compareFunc);
  std::vector<int32_t> amap0(vcount0, -1);
  for (int32_t a = 0, vcounter = 0; a < vcount0; ++a) {
    const auto att = attributes0.vectorAtIndex<T>(a);
    const auto it = uniqueAttributes.find(att);
    if (it == uniqueAttributes.end()) { // new attribute
      uniqueAttributes[att] = a;
      amap0[a] = vcounter++;
    } else {
      assert(it->second >= 0 && it->second < vcount0);
      assert(amap0[it->second] >= 0 && amap0[it->second] < vcounter);
      amap0[a] = amap0[it->second];
    }
  }

  const auto vcount1 = int32_t(uniqueAttributes.size());
  assert(vcount1 >= 0 && vcount1 <= vcount0);
  auto info1 = info0;
  info1.vectorCount = vcount1;
  info1.indexCount = geomCtx.codedIndexCount();
  info1.deduplicatedValues = true;

  auto status = init(info1, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  for(const auto & it : uniqueAttributes) {
    const int32_t* vec;
    assert(it.second >= 0 && it.second < vcount0);
    const auto aindex = amap0[it.second];
    assert(aindex >= 0 && aindex < vcount1);
    const auto shift = aindex * ccount;
    if constexpr (std::is_same_v<T, int32_t>) {
      vec = it.first;
    } else {
      vec = buffers0.values.vectorAtIndex<int32_t>(it.second);
    }
    for (int32_t c = 0; c < ccount; ++c) {
      _attributes[shift + c] = vec[c] - _origin[c];
    }
  }

  const auto fcount = geomCtx.codedFaceCount();
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto& facesRotations = geomReordering.faceIndicesRotations();
  for (int32_t findex = 0; findex < fcount; ++findex) {
    const auto rot = facesRotations[findex];
    const auto k0 = facesStartIndices[findex];
    const auto k1 = facesStartIndices[findex + 1];
    const auto faceDegree = k1 - k0;
    for (int32_t k = k0; k < k1; ++k) {
      const auto cindex = k0 + (k - k0 + rot) % faceDegree;
      assert(cindex >= 0 && cindex < vcount0);
      const auto aindex = amap0[cindex];
      assert(aindex >= 0 && aindex < vcount1);
      _indices[k] = aindex;
    }
  }

  return Error::OK;
}

Error
CornerAttributeContext::initWithDeduplicatedImplicitIndices(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy
  )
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
    return Error::OK;
  }

Error
CornerAttributeContext::fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const
{
  return _meshpartInfo.explicitIndices
    ? fillMeshpartBuffersWithExplicitIndices(buffers)
    : fillMeshpartBuffersWithImplicitIndices(buffers);
}

Error
CornerAttributeContext::fillMeshpartBuffersWithExplicitIndices(
    AttributeMeshpartBuffers& buffers) const {
  assert(_geomCtx != nullptr);
  const auto icount = _geomCtx->reconIndexCount();
  auto& outIndices = buffers.indices;
  for (int32_t i = 0; i < icount; ++i) {
    outIndices.vectorAtIndex<int32_t>(i)[0] = _indices[i];
  }

  auto& outValues = buffers.values;
  const auto vcount = vectorCount();
  const auto ccount = componentsPerVector();
  const auto att0 = _origin;
  for (int32_t a = 0, c = 0; a < vcount; ++a) {
    const auto outAtt = outValues.vectorAtIndex<int32_t>(a);
    for (int32_t k = 0; k < ccount; ++k, ++c) {
      outAtt[k] = _attributes[c] + att0[k];
    }
  }

  return Error::OK;
}

Error
CornerAttributeContext::fillMeshpartBuffersWithImplicitIndices(
    AttributeMeshpartBuffers& buffers) const {
  assert(_geomCtx != nullptr);
  const auto icount = _geomCtx->reconIndexCount();
  auto& outIndices = buffers.indices;
  if (outIndices.data != nullptr && outIndices.vectorCount == icount) {
    for (int32_t i = 0; i < icount; ++i) {
      outIndices.vectorAtIndex<int32_t>(i)[0] = i;
    }
  }

  auto& outValues = buffers.values;
  const auto ccount = componentsPerVector();
  const auto att0 = _origin;
  for (int32_t c = 0; c < icount; ++c) {
    const auto aindex = _indices[c];
    assert(aindex >= 0 && aindex < vectorCount());
    const auto shift = aindex * ccount;
    const auto outAtt = outValues.vectorAtIndex<int32_t>(c);
    for (int32_t k = 0; k < ccount; ++k) {
      outAtt[k] = _attributes[shift + k] + att0[k];
    }
  }

  return Error::OK;
}

}  // namespace pmc
