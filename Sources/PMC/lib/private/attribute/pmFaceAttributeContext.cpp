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

#include <lib/private/attribute/pmFaceAttributeContext.hpp>
#include <lib/private/pmConnectivityRegularizer.hpp>

#include <unordered_map>

namespace pmc {

Error
FaceAttributeContext::init(
    const AttributeMeshpartInfo& info,
    const GeometryContext& geomCtx) {
  auto status = AttributeContext::init(info, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  _attributeToFaceMap.assign(vectorCount(), -1);

  return Error::OK;
}

Error
FaceAttributeContext::init(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  const DeduplicationStrategy deduplicationStrategy)
{
  _geomReordering = &geomReordering;
  const auto &info = attributeMeshpart.info;
  if (info.explicitIndices) {
    return initWithExplicitIndices(attributeMeshpart, geomCtx, geomReordering);
  }

  return deduplicationStrategy == DeduplicationStrategy::SKIP
      ? initWithImplicitIndices(attributeMeshpart, geomCtx, geomReordering)
      : initWithDeduplicatedImplicitIndices(
            attributeMeshpart, geomCtx, geomReordering);
}

Error
FaceAttributeContext::initWithImplicitIndices(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering)
{
  _geomReordering = &geomReordering;
  auto info = attributeMeshpart.info;
  assert(!info.deduplicatedValues);

  const bool hasConnReg = geomCtx.connectivityRegularized();
  if (hasConnReg) {
    const auto status = ConnectivityRegularizer::doRegularization(
      geomCtx, info.componentsPerVector,
      attributeMeshpart.buffers.values, _attributes);
    if (status != Error::OK) {
      return status;
    }
    info.vectorCount = geomCtx.codedFaceCount();
  }

  auto status = init(info, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  const auto& buffers = attributeMeshpart.buffers;
  const auto& attributes = buffers.values;
  const auto attributeCount = vectorCount();
  const auto dim = componentsPerVector();
  for (int32_t a = 0, c = 0; a < attributeCount; ++a) {
    const auto att = hasConnReg
      ? _attributes.data() + a * dim
      : attributes.vectorAtIndex<int32_t>(a);
    for (int32_t k = 0; k < dim; ++k, ++c) {
      _attributes[c] = att[k] - _origin[k];
    }
  }

  const auto faceCount = geomCtx.codedFaceCount();
  for(int32_t f = 0; f < faceCount; ++f) {
    _indices[f] = f;
  }
  _attributeToFaceMap = _indices;

  return Error::OK;
}

Error
FaceAttributeContext::initWithDeduplicatedImplicitIndices(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering)
{
  _geomReordering = &geomReordering;
  const auto &info0 = attributeMeshpart.info;
  const auto ccount = info0.componentsPerVector;

  const auto hashFunc = [&](const int32_t * const vec) {
    auto seed = std::hash<int32_t>()(vec[0]);
    for (int32_t i = 1; i < ccount; ++i) {
      seed ^= std::hash<int32_t>()(vec[i]) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
    return seed;
  };

  auto compareFunc = [&](const int32_t * const lhs, const int32_t * const rhs) {
    for (int32_t i = 0; i < ccount; ++i) {
      if (lhs[i] != rhs[i]) {
        return false;
      }
    }
    return true;
  };

  const auto& buffers0 = attributeMeshpart.buffers;
  const auto& attributes0 = buffers0.values;
  const auto codedFaceCount = geomCtx.codedFaceCount();

  const bool hasConnReg = geomCtx.connectivityRegularized();
  std::vector<int32_t> attributes2;
  if (hasConnReg) {
    const auto status = ConnectivityRegularizer::doRegularization(
      geomCtx, ccount, attributes0, attributes2);
    if (status != Error::OK) {
      return status;
    }
  }
  const auto attributeCount0 = hasConnReg ? codedFaceCount : info0.vectorCount;

  std::unordered_map<
      const int32_t * const,
      int32_t,
      decltype(hashFunc),
      decltype(compareFunc)> uniqueAttributes(attributeCount0, hashFunc, compareFunc);

  _indices.resize(attributeCount0);
  for (int32_t a = 0, vcounter = 0; a < attributeCount0; ++a) {
    const auto att = hasConnReg
      ? attributes2.data() + a * ccount
      : attributes0.vectorAtIndex<int32_t>(a);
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
  auto info1 = info0;
  info1.vectorCount = attributeCount1;
  info1.indexCount = codedFaceCount;
  info1.deduplicatedValues = true;

  auto status = init(info1, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  for(const auto & it : uniqueAttributes) {
    const auto att = it.first;
    assert(it.second >= 0 && it.second < attributeCount0);
    const auto aindex = _indices[it.second];
    assert(aindex >= 0 && aindex < attributeCount1);
    const auto shift = aindex * ccount;
    for (int32_t c = 0; c < ccount; ++c) {
      _attributes[shift + c] = att[c] - _origin[c];
    }
  }

  const auto& ifmap = geomReordering.inverseFaceMap();
  for(int32_t f = 0; f < codedFaceCount; ++f) {
    const auto findex = ifmap[f];
    assert(findex >= 0 && findex < codedFaceCount);
    const auto aindex = _indices[findex];
    assert(aindex >= 0 && aindex < attributeCount1);
    if (_attributeToFaceMap[aindex] == -1) {
      _attributeToFaceMap[aindex] = findex;
    }
  }

  return Error::OK;
}

Error
FaceAttributeContext::initWithExplicitIndices(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering)
{
  _geomReordering = &geomReordering;
  auto info = attributeMeshpart.info;
  assert(!info.deduplicatedValues);
  const bool hasConnReg = geomCtx.connectivityRegularized();
  if (hasConnReg) {
    info.indexCount = geomCtx.codedFaceCount();
  }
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

  const auto faceCount = geomCtx.codedFaceCount();
  const auto& indices = buffers.indices;
  const auto& ifmap = geomReordering.inverseFaceMap();
  if (hasConnReg) {
    const auto status = ConnectivityRegularizer::doRegularization(
      geomCtx, 1, indices, _indices);
    if (status != Error::OK) {
      return status;
    }
    for(int32_t f = 0; f < faceCount; ++f) {
      const auto findex = ifmap[f];
      assert(findex >= 0 && findex < faceCount);
      const auto aindex = _indices[findex];
      if (_attributeToFaceMap[aindex] == -1) {
        _attributeToFaceMap[aindex] = findex;
      }
    }
  } else {
    for(int32_t f = 0; f < faceCount; ++f) {
      const auto findex = ifmap[f];
      assert(findex >= 0 && findex < faceCount);
      const auto aindex = indices.vectorAtIndex<int32_t>(findex)[0];
      assert(aindex >= 0 && aindex < attributeCount);
      _indices[findex] = aindex;
      if (_attributeToFaceMap[aindex] == -1) {
        _attributeToFaceMap[aindex] = findex;
      }
    }
  }

  return Error::OK;
}

Error
FaceAttributeContext::fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const
{
  auto& outValues = buffers.values;
  const auto attributeCount = vectorCount();
  const auto dim = componentsPerVector();
  const auto att0 = _origin;

  if (hasExplicitIndices()) {
    // copy attribute values and add origin
    for (int32_t aindex = 0, c = 0; aindex < attributeCount; ++aindex) {
      const auto outAtt = outValues.vectorAtIndex<int32_t>(aindex);
      for (int32_t k = 0; k < dim; ++k, ++c) {
        outAtt[k] = _attributes[c] + att0[k];
      }
    }

    // copy attribute indices
    auto& outIndices = buffers.indices;
    const auto icount = attributeIndexCount();
    assert(icount == faceCount());
    for (int32_t i = 0; i < icount; ++i) {
      outIndices.vectorAtIndex<int32_t>(i)[0] = _indices[i];
    }
  } else {
    // copy attribute values and add origin
    for (int32_t vindex = 0; vindex < _indices.size(); ++vindex) {
      const auto aindex = _indices[vindex];
      assert(aindex >= 0 && aindex < attributeCount);
      const auto outAtt = outValues.vectorAtIndex<int32_t>(vindex);
      const auto shift = aindex * dim;
      for (int32_t k = 0; k < dim; ++k) {
        outAtt[k] = _attributes[shift + k] + att0[k];
      }
    }
  }

  return Error::OK;
}

int32_t FaceAttributeContext::predictionNeighborhoodInfo(
  const int32_t attrIndex,
  AttributePredictionInfo& pinfo) const
{
  assert(_geomCtx != nullptr);
  // faceIndex is in native order (not decoder)
  const auto faceIndex = _attributeToFaceMap[attrIndex];
  auto& neigh0 = pinfo.neighbs[0];
  auto& neigh1 = pinfo.neighbs[1];

  // prediciton neighborhood 1 not used
  neigh1.gindex = -1;
  neigh1.apred = neigh1.gpred = Vec3<int32_t>(-1);

  neigh0.apred = neigh0.gpred = Vec3<int32_t>(-1);

  if (faceIndex == -1) {
    neigh0.gindex = -1;
    return 0;
  }

  const std::vector<int32_t>* fmap = nullptr;
  const std::vector<int32_t>* ifmap = nullptr;
  if (_geomReordering != nullptr) {
    fmap = &_geomReordering->faceMap();
    ifmap = &_geomReordering->inverseFaceMap();
  }

  auto mapped = [&](int i) {
    return fmap == nullptr || i < 0 ? i : (*fmap)[i];
  };

  auto imapped = [&](int i) {
    return ifmap == nullptr || i < 0 ? i : (*ifmap)[i];
  };

  const auto f = mapped(faceIndex); // face index in decoding order

  // fill prediciton neighborhood 0
  neigh0.gindex = faceIndex;

  const CornerTable& ct = _geomCtx->cornerTable();
  const int32_t ci0 = ct.firstFaceCornerIndex(f);
  const int32_t ci1 = ct.firstFaceCornerIndex(f + 1);
  std::vector<int32_t> nf;
  for (int32_t ci = ci0; ci < ci1; ci++) {
    int32_t left = ct.swingLeft(ci);
    if (left < 0)
      continue;
    int fi = ct.faceIndex(left);
    if (fi < 0 || fi >= f)
      continue;
    bool duplicate = false;
    for (int i = 0; i < 3; i++)
      if (imapped(fi) == neigh0.gpred[i])
        duplicate = true;
    if (duplicate)
      continue;

    // The goal is to kept the three most recent neighbors
    // Recent neighbors have higher values of `fi`
    if (fi < mapped(neigh0.gpred[2]))
      continue;
    neigh0.gpred[2] = imapped(fi);

    for (int i = 2; i > 0; i--) {
      if (mapped(neigh0.gpred[i]) < mapped(neigh0.gpred[i - 1]))
        break;
      std::swap(neigh0.gpred[i], neigh0.gpred[i - 1]);
    }
  }

  for(int32_t k = 0; k < 3; ++k) {
    const auto findex = neigh0.gpred[k];

    neigh0.apred[k] = findex >= 0 ? _indices[findex] : -1;
  }

  return 0;
}

Error
FaceAttributeContext::estimateNormals(
  std::vector<NVec>& normals, const bool octahedral) const
{
  return Error::OK;
}

}  // namespace pmc
