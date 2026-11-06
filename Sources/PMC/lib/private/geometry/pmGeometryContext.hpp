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

#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmCornerTable.hpp>
#include <lib/private/pmMath.hpp>
#include <lib/private/pmCornerTable.hpp>

#include <list>

namespace pmc {

class GeometryContext {
public:
  Error init(
    const ImplGeomMeshpartInfo& info, const GVec& origin, const GVec& valueMax);

  Error init(
    const GeometryMeshpart& geometryMeshpart,
    const GVec& origin, const GVec& valueMax);

  Error fillMeshpartBuffers(GeometryMeshpartBuffers& buffers) const;

  const ImplGeomMeshpartInfo& geometryMeshpartInfo() const { return _meshpartInfo; }

  ImplGeomMeshpartInfo& geometryMeshpartInfo() { return _meshpartInfo; }

  int32_t codedVertexCount() const { return _meshpartInfo.codedVertexCount; }
  int32_t reconVertexCount() const { return _meshpartInfo.vertexCount; }

  // The number of faces actually coded.  May be less than reconFaceCount.
  int32_t codedFaceCount() const { return _meshpartInfo.codedFaceCount; }

  // The number of faces input to the encoder, or output by the decoder.
  int32_t reconFaceCount() const { return _meshpartInfo.faceCount; }

  // The number of indices actually coded.  May be less than reconIndexCount.
  int32_t codedIndexCount() const { return _meshpartInfo.codedIndexCount; }

  // The number of indices input to the encoder, or output by the decoder.
  int32_t reconIndexCount() const { return _meshpartInfo.indexCount; }

  const GVec& geometryOrigin() const { return _origin; }

  const GVec& directBits() const { return _directBits; }

  const GVec& valueMax() const { return _valueMax; }

  const std::vector<int8_t>& vertexPredInfo() const { return _vertexPredInfo; }

  std::vector<int8_t>& vertexPredInfo() { return _vertexPredInfo; }

  int8_t& vertexPredInfo(const int32_t vertexIndex)
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPredInfo.size());
    return _vertexPredInfo[vertexIndex];
  }

  int8_t vertexPredInfo(const int32_t vertexIndex) const
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPredInfo.size());
    return _vertexPredInfo[vertexIndex];
  }

  const std::vector<Vec3<int32_t>>& vertexPredictionNeighborhoods0() const
  {
    return _vertexPred0;
  }

  std::vector<Vec3<int32_t>>& vertexPredictionNeighborhoods0() { return _vertexPred0; }

  const std::vector<Vec3<int32_t>>& vertexPredictionNeighborhoods1() const
  {
    return _vertexPred1;
  }

  std::vector<Vec3<int32_t>>& vertexPredictionNeighborhoods1() { return _vertexPred1; }

  const std::vector<Vec3<int32_t>>& vertexPredictionNeighborhoods2() const
  {
    return _vertexPred2;
  }

  std::vector<Vec3<int32_t>>& vertexPredictionNeighborhoods2() { return _vertexPred2; }

  const Vec3<int32_t>& vertexPredictionNeighborhood0(const int32_t vertexIndex) const
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPred0.size());
    return _vertexPred0[vertexIndex];
  }

  Vec3<int32_t>& vertexPredictionNeighborhood0(const int32_t vertexIndex)
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPred0.size());
    return _vertexPred0[vertexIndex];
  }

  const Vec3<int32_t>& vertexPredictionNeighborhood1(const int32_t vertexIndex) const
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPred1.size());
    return _vertexPred1[vertexIndex];
  }

  Vec3<int32_t>& vertexPredictionNeighborhood1(const int32_t vertexIndex)
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPred1.size());
    return _vertexPred1[vertexIndex];
  }

  const Vec3<int32_t>& vertexPredictionNeighborhood2(const int32_t vertexIndex) const
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPred2.size());
    return _vertexPred2[vertexIndex];
  }

  Vec3<int32_t>& vertexPredictionNeighborhood2(const int32_t vertexIndex)
  {
    assert(vertexIndex >= 0 && vertexIndex < _vertexPred2.size());
    return _vertexPred2[vertexIndex];
  }

  const GVec& position(const int32_t vertexIndex) const
  {
    assert(vertexIndex >= 0 && vertexIndex < _positions.size());
    return _positions[vertexIndex];
  }

  GVec& position(const int32_t vertexIndex)
  {
    assert(vertexIndex >= 0 && vertexIndex < _positions.size());
    return _positions[vertexIndex];
  }

  const std::vector<GVec>& positions() const { return _positions; }

  std::vector<GVec>& positions() { return _positions; }

  const std::vector<int32_t>& indices() const { return _indices; }

  std::vector<int32_t>& indices() { return _indices; }

  std::vector<int32_t>& deduplicatedIndices() { return _deduplicatedIndices; }

  const std::vector<int32_t>& deduplicatedIndices() const { return _deduplicatedIndices; }

  const std::vector<int32_t>& facesStartIndices() const
  {
    return _facesStartIndices;
  }

  std::vector<int32_t>& facesStartIndices() { return _facesStartIndices; }

  int32_t
  vertexIndex(const int32_t faceIndex, const int32_t vertexInFaceIndex) const
  {
    return _indices[_facesStartIndices[faceIndex] + vertexInFaceIndex];
  }

  // Connectivity regularization.
  const std::vector<std::array<int32_t, 4>>& irregularEdges() const
  {
    return _irregularEdges;
  }
  std::vector<std::array<int32_t, 4>>& irregularEdges()
  {
    return _irregularEdges;
  }
  const std::vector<int8_t>& regularizedEdges() const { return _regularizedEdges; }
  std::vector<int8_t>& regularizedEdges() { return _regularizedEdges; }
  const std::vector<int32_t>& triangleToQuad() const { return _triangleToQuad; }
  std::vector<int32_t>& triangleToQuad() { return _triangleToQuad; }

  bool connectivityRegularized() const
  {
    return _meshpartInfo.connectivityRegularized;
  }

  bool& connectivityRegularized()
  {
    return _meshpartInfo.connectivityRegularized;
  }

  MeshFaceType meshFaceType() const { return _meshpartInfo.faceType; }

  bool hasDeduplicatedValues() const
  {
    return _meshpartInfo.deduplicatedValues;
  }

  const Adjacency<int32_t>& vertexToFaceMap() const
  {
    return _vertexToFaceMap;
  }

  Adjacency<int32_t>& vertexToFaceMap() { return _vertexToFaceMap; }

  const GeometryMeshpartInfo& originalMeshpartInfo() const
  {
    return _originalMeshpartInfo;
  }
  GeometryMeshpartInfo& originalMeshpartInfo() { return _originalMeshpartInfo; }

  const std::vector<GVec>& originalPositions() const
  {
    return _originalPositions;
  }
  std::vector<GVec>& originalPositions() { return _originalPositions; }

  const std::vector<int32_t>& originalFacesStartIndices() const
  {
    return _originalFacesStartIndices;
  }
  std::vector<int32_t>& originalFacesStartIndices() {
    return _originalFacesStartIndices;
  }

  const std::vector<int32_t>& originalIndices() const
  {
    return _originalIndices;
  }
  std::vector<int32_t>& originalIndices() { return _originalIndices; }

  const std::vector<int32_t>& regularizedIndices() const
  {
    return _regularizedIndices;
  }
  std::vector<int32_t>& regularizedIndices() { return _regularizedIndices; }

  int32_t regEdgeCount() const { return _meshpartInfo.regEdgeCount; }

  int32_t& regEdgeCount() { return _meshpartInfo.regEdgeCount; }

  bool hasDeduplicatedGeometry() const { return _meshpartInfo.deduplicatedVertices; }

  void setDeduplicatedGeometry(
    std::vector<GVec>&& deduplicatedPositions,
    std::vector<int32_t>&& deduplicatedIndices);

  void revertDeduplicatedGeometry();

  void applyFaceIndicesRotations(
    const std::vector<int32_t>& rotations,
    std::vector<int32_t>& indices) const;

  CornerTable& cornerTable() { return _ct; }
  const CornerTable& cornerTable() const { return _ct; }
  CornerTable& cornerTableDedup() { return _ctDedup; }
  const CornerTable& cornerTableDedup() const { return _ctDedup; }

private:
  // The _vertexPredInfo[i] indicates a special prediction method for the i-th vertex:
  //    0 - None.
  //    1 - Within parallelogram prediction.
  //    2 - Quad tromino prediction.
  //    3 - Hexagon prediction.
  // TODO(vytyaz): Make this an enum {NONE, WITHIN_PARALLELOGRAM, QUAD_TROMINO, HEXAGON}.
  std::vector<int8_t> _vertexPredInfo;
  std::vector<Vec3<int32_t>> _vertexPred0;
  std::vector<Vec3<int32_t>> _vertexPred1;
  std::vector<Vec3<int32_t>> _vertexPred2;
  std::vector<GVec> _positions;
  std::vector<int32_t> _indices;
  std::vector<int32_t> _facesStartIndices;
  Adjacency<int32_t> _vertexToFaceMap;

  // Origin in sequence coordinate system
  GVec _origin {0};

  // Maximum coded value
  GVec _valueMax {0};

  // The number of bits to code non-predicted values
  GVec _directBits;

  ImplGeomMeshpartInfo _meshpartInfo;

  // Connectivity regularization.
  std::vector<std::array<int32_t, 4>> _irregularEdges;
  std::vector<int8_t> _regularizedEdges;
  std::vector<int32_t> _triangleToQuad;

  GeometryMeshpartInfo _originalMeshpartInfo;
  std::vector<GVec> _originalPositions;
  std::vector<int32_t> _originalIndices;
  std::vector<int32_t> _originalFacesStartIndices;
  std::vector<int32_t> _deduplicatedIndices;

  // Indices after connectivity regularization and before deduplication.
  // Without connectivity regularization, _regularizedIndices
  // is the same as _originalIndices.
  std::vector<int32_t> _regularizedIndices;

  CornerTable _ct;  // corner table of regularized geometry
  CornerTable _ctDedup;  // corner table of deduplicated geometry
};

}  // namespace pmc
