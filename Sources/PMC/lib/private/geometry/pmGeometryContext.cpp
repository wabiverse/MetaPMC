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

#include <lib/private/geometry/pmGeometryContext.hpp>

#include <lib/private/pmCodecPrivate.hpp>

#include <algorithm>

namespace pmc {
Error
GeometryContext::init(
  const ImplGeomMeshpartInfo& info, const GVec& origin, const GVec& valueMax)
{
  const auto vertexCount = info.codedVertexCount;
  const auto faceCount = info.codedFaceCount;
  const auto indexCount = info.codedIndexCount;
  _originalMeshpartInfo = _meshpartInfo = info;
  _positions.resize(vertexCount);
  _vertexPredInfo.assign(vertexCount, 0);
  _vertexPred0.assign(vertexCount, -1);
  _vertexPred1.assign(vertexCount, -1);
  _vertexPred2.assign(vertexCount, -1);
  _facesStartIndices.resize(faceCount + 1);
  _facesStartIndices[0] = 0;
  _indices.resize(indexCount);

  if (info.connectivityRegularized) {
    _irregularEdges.clear();
    _irregularEdges.reserve(faceCount / 4);
    _regularizedEdges.assign(faceCount, -1);
    _triangleToQuad.assign(faceCount, -1);
  }

  _origin = origin;
  _valueMax = valueMax;
  for (int32_t k = 0; k < 3; ++k)
    _directBits[k] = xtd::bit_width(uint32_t(valueMax[k]));

  return Error::OK;
}

Error
GeometryContext::init(
  const GeometryMeshpart& geometryMeshpart,
  const GVec& origin, const GVec& valueMax)
{
  ImplGeomMeshpartInfo gmpi {
    /* GeometryMeshpartInfo */ geometryMeshpart.info,
    /* .codedVertexCount */ geometryMeshpart.info.vertexCount,
    /* .codedFaceCount */ geometryMeshpart.info.faceCount,
    /* .codedIndexCount */ geometryMeshpart.info.indexCount,
  };
  auto status = init(gmpi, origin, valueMax);
  if (status != Error::OK) {
    return status;
  }

  const auto& buffers = geometryMeshpart.buffers;
  const auto& positions0 = buffers.positions;
  const auto vcount = reconVertexCount();
  for (int32_t v = 0; v < vcount; ++v) {
    const auto pt = positions0.vectorAtIndex<int32_t>(v);
    _positions[v] = GVec(pt[0], pt[1], pt[2]) - origin;
  }

  const auto fcount = reconFaceCount();
  if (buffers.faceDegrees.data != nullptr) {
    const auto& faceDegrees = buffers.faceDegrees;
    for (int32_t f = 0; f < fcount; ++f) {
      _facesStartIndices[f + 1] =
        _facesStartIndices[f] + faceDegrees.vectorAtIndex<int32_t>(f)[0];
    }
  } else {
    for (int32_t f = 1; f <= fcount; ++f) {
      _facesStartIndices[f] = 3 * f;
    }
  }

  const auto& indices0 = buffers.indices;
  const auto icount = reconIndexCount();
  for (int32_t i = 0; i < icount; ++i) {
    _indices[i] = indices0.vectorAtIndex<int32_t>(i)[0];
  }

  if (_meshpartInfo.connectivityRegularized) {
    _originalIndices = _indices;
    _originalFacesStartIndices = _facesStartIndices;
  }

  return Error::OK;
}

Error
GeometryContext::fillMeshpartBuffers(GeometryMeshpartBuffers& buffers) const
{
  auto& outPositions = buffers.positions;
  const auto vcount = reconVertexCount();
  const auto origin = geometryOrigin();
  for (int32_t v = 0; v < vcount; ++v) {
    const auto pt = _positions[v] + origin;
    int32_t* const outPos = outPositions.vectorAtIndex<int32_t>(v);
    outPos[0] = pt[0];
    outPos[1] = pt[1];
    outPos[2] = pt[2];
  }

  auto& outFaceDegrees = buffers.faceDegrees;
  const auto fcount = reconFaceCount();
  outFaceDegrees.vectorCount = fcount;
  for (int32_t f = 0; f < fcount; ++f) {
    outFaceDegrees.vectorAtIndex<int32_t>(f)[0] =
      _facesStartIndices[f + 1] - _facesStartIndices[f];
  }

  auto& outIndices = buffers.indices;
  const auto icount = reconIndexCount();
  outIndices.vectorCount = icount;
  for (int32_t i = 0; i < icount; ++i) {
    outIndices.vectorAtIndex<int32_t>(i)[0] = _indices[i];
  }
  return Error::OK;
}

void
GeometryContext::setDeduplicatedGeometry(
  std::vector<GVec>&& deduplicatedPositions,
  std::vector<int32_t>&& deduplicatedIndices)
{
  _meshpartInfo.deduplicatedVertices =
    _originalMeshpartInfo.deduplicatedVertices = true;
  _originalPositions = std::move(_positions);
  _regularizedIndices = std::move(_indices);

  _positions = std::move(deduplicatedPositions);
  _indices = std::move(deduplicatedIndices);
  _meshpartInfo.codedVertexCount = _positions.size();
}

void
GeometryContext::revertDeduplicatedGeometry()
{
  _deduplicatedIndices = std::move(_indices);
  _positions = std::move(_originalPositions);
  _indices = std::move(_regularizedIndices);
  _meshpartInfo.codedVertexCount = _originalPositions.size();
}

void
GeometryContext::applyFaceIndicesRotations(
  const std::vector<int32_t>& rotations, std::vector<int32_t>& indices) const
{
  for (int32_t fi = 0; fi < codedFaceCount(); ++fi) {
    const int32_t rot = rotations[fi];
    if (rot == 0) {
      continue;
    }
    const int32_t k0 = _facesStartIndices[fi];
    const int32_t k1 = _facesStartIndices[fi + 1];

    std::rotate(indices.begin() + k0, indices.begin() + k0 + rot,
                indices.begin() + k1);
  }
}

}  // namespace pmc
