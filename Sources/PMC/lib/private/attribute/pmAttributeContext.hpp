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

#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/geometry/pmGeometryReorderingInfo.hpp>
#include <lib/private/pmCircularBuffer.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmCornerTable.hpp>
#include <lib/private/pmMath.hpp>
#include <lib/public/pmc/pmCodec.hpp>

namespace pmc {

struct AttributeNeighborhoodInfo {
  Vec3<int32_t> apred {-1};
  Vec3<int32_t> gpred {-1};
  int32_t gindex {-1};
};

struct AttributePredictionInfo {
  AttributeNeighborhoodInfo neighbs[2];
};

class AttributeContext {
public:
  AttributeContext() = default;
  AttributeContext(const AttributeContext&) = delete;
  AttributeContext& operator=(const AttributeContext&) = delete;
  virtual ~AttributeContext() = default;

  void setCoordSystem(
    const AttributeMeshpartInfo& info,
    const AVec& origin,
    const AVec& valueMax);

  virtual Error init(
    const AttributeMeshpartInfo& info,
    const GeometryContext& geomCtx);

  virtual Error init(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    const DeduplicationStrategy deduplicationStrategy) = 0;

  virtual Error initState();

  virtual Error fillMeshpartBuffers(AttributeMeshpartBuffers& buffers) const = 0;

  virtual Error
  estimateNormals(std::vector<NVec>& normals, const bool octahedral) const = 0;

  virtual int32_t predictionNeighborhoodInfo(
    const int32_t attrIndex,
    AttributePredictionInfo& pinfo) const;

  std::vector<int32_t>& attributes() { return _attributes; }

  const std::vector<int32_t>& attributes() const { return _attributes; }

  const void attributeOrigin(AVec&& vec) { _origin = std::move(vec); }

  const AVec& attributeOrigin() const { return _origin; }

  const AVec& directBits() const { return _directBits; }

  const AVec& valueMax() const { return _valueMax; }

  const AttributeMeshpartInfo& attributeMeshpartInfo() const { return _meshpartInfo; }

  AttributeMeshpartInfo& attributeMeshpartInfo() { return _meshpartInfo; }

  int32_t geometryIndexCount() const
  {
    assert(_geomCtx != nullptr);
    return _geomCtx->codedIndexCount();
  }

  GVec position(const int32_t vertexIndex) const
  {
    assert(_geomCtx != nullptr);
    return _geomCtx->position(vertexIndex);
  }

  GVec faceCentroid(const int32_t faceIndex) const;

  const int32_t* attribute(const int32_t attrIndex) const
  {
    assert(attrIndex >= 0 && attrIndex < vectorCount());
    return _attributes.data() + attrIndex * componentsPerVector();
  }

  const std::vector<int32_t>& geometeryIndices() const
  {
    assert(_geomCtx != nullptr);
    return _geomCtx->indices();
  }

  const std::vector<GVec>& positions() const
  {
    assert(_geomCtx != nullptr);
    return _geomCtx->positions();
  }

  int32_t vectorCount() const { return _meshpartInfo.vectorCount; }

  int32_t componentsPerVector() const
  {
    return _meshpartInfo.componentsPerVector;
  }

  // Value of one in original coordinate system for normal predictors.
  int32_t oneOcs() const { return _oneOcs; }

  AttributeType attributeType() const { return _meshpartInfo.type; }

  AttributeScope attributeScope() const { return _meshpartInfo.scope; }

  bool hasExplicitIndices() const { return _meshpartInfo.explicitIndices; }

  bool hasDeduplicatedValues() const { return _meshpartInfo.deduplicatedValues; }

  int32_t faceCount() const
  {
    assert(_geomCtx != nullptr);
    return _geomCtx->codedFaceCount();
  }

  int32_t vertexCount() const
  {
    assert(_geomCtx != nullptr);
    return _geomCtx->reconVertexCount();
  }

  const std::vector<int32_t>& facesStartIndices() const
  {
    assert(_geomCtx != nullptr);
    return _geomCtx->facesStartIndices();
  }

  MeshFaceType meshFaceType() const { return _geomCtx->meshFaceType(); }

  const std::vector<int32_t>& attributeIndices() const { return _indices; }

  std::vector<int32_t>& attributeIndices() { return _indices; }

  const std::vector<int32_t>& attributeOriginalIndices() const {
    return _originalIndices;
  }

  std::vector<int32_t>& attributeOriginalIndices() { return _originalIndices; }

  // Returns indices used to construct corner table.
  virtual const std::vector<int32_t>& attributeCornerTableIndices() {
    return _indices;
  }

  int32_t attributeIndexCount() const
  {
    return int32_t(_indices.size());
  }

  Error computeCornerTable(
    const std::vector<int32_t>& indices,
    const GeometryReorderingInfo* geomReordering = nullptr)
  {
    const auto* ifmap =
      geomReordering ? &(geomReordering->inverseFaceMap()) : nullptr;
    _cornerTable = &_attrCornerTable;
    return _attrCornerTable.init(
      indices, _geomCtx->facesStartIndices(), ifmap, vectorCount());
  }

  const CornerTable& cornerTable() const { return *_cornerTable; }

  const std::vector<bool>& status() const { return _status; }

  std::vector<bool>& status() { return _status; }

  const GeometryContext* geomCtx() const { return _geomCtx; }

  CircularBuffer<ASubVec, 3>& accurateResidualHistory()
  {
    return _accurateResidualHistory;
  }

protected:
  const GeometryContext* _geomCtx {nullptr};
  std::vector<int32_t> _attributes;
  std::vector<int32_t> _indices;
  std::vector<int32_t> _originalIndices;

  // Origin of slice in data in sequence coordinate system
  AVec _origin;

  // The value of 1 in the original coordinate system
  int32_t _oneOcs;

  // Maximium coded value
  AVec _valueMax;

  // The number of bits to code non-predicted attribute values
  AVec _directBits;

  AttributeMeshpartInfo _meshpartInfo;
  CornerTable _attrCornerTable;
  const CornerTable *_cornerTable;
  std::vector<bool> _status;
  CircularBuffer<ASubVec, 3> _accurateResidualHistory;
};

}  // namespace pmc
