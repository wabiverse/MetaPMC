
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

#include <lib/private/attribute/pmSparseAttributePredictor.hpp>

namespace pmc {

void
SparseAttributeLinearPredictor::updateMultiwayPredictionCosts(
    const int32_t attrIndex)
{
  assert(0); // multiway prediction for meshpart attributes is not enabled
  return;
}

void
SparseAttributeLinearPredictor::updateSinglewayPredictionCosts(
    const int32_t attrIndex)
{
  assert(0); // singleway prediction for meshpart attributes is not enabled
  return;
}

PredictionConfig
SparseAttributeLinearPredictor::computePredictors(
   const int32_t attrIndex, AttributePredictorSet& predSet) const
{
  const auto dim = activeComponentsPerVector();
  const int32_t selection[] = {0, 1, 2, 3};
  predSet.preds.fill(ASubVec());
  predSet.count = 0;
  for (const auto k : selection) {
    const auto pindex = _cachePreds.get(k);
    if (pindex == -1) {
      break;
    }

    auto& pred = predSet.preds[predSet.count++].value();
    const auto attr = getAttribute(pindex);
    for (int32_t i = 0; i < dim; ++i) {
      pred[i] = attr[i];
    }
  }

  if (predSet.count == 0) {
    predSet.count = 1;
    predSet.preds[0] = std::nullopt;
  }

  assert(predSet.count >= 1 && predSet.count <= 4);

  return PredictionConfig::ZERO_NEIGHBORS;

  //  predSet.count = std::min(attrIndex, 4);
  //  auto& preds = predSet.preds;
  //  for(int32_t p = 0; p < predSet.count; ++p) {
  //    const auto pindex = attrIndex - p - 1;
  //    assert(pindex >= 0 && pindex < attrIndex);
  //    auto& pred = predSet.preds[p];
  //    const auto attr = getAttribute(pindex);
  //    for (int32_t i = 0; i < dim; ++i) {
  //      pred[i] = attr[i];
  //    }
  //  }
  //
  //  if (!predSet.count) {
  //    predSet.preds[0] = 0;
  //    predSet.count = 1;
  //  }
  //
  //  assert(predSet.count >= 1 && predSet.count <= 4);
  //
  //  return PredictionConfig::ZERO_NEIGHBORS;
}

void
SparseAttributeCreaseIndicesPredictor::computePredictors(
  std::vector<int32_t>& predictions)
{
  const auto vertex0 = _cache.get(0);
  const auto vertex1 = _cache.get(1);
  const auto vertex2 = _cache.get(2);
  assert(vertex0 >= 0);

  const auto geomCtx = _attrCtx.geomCtx();
  const auto& facesStartIndices = geomCtx->facesStartIndices();
  const auto& vertexToFaceMap = geomCtx->vertexToFaceMap();
  const auto& neighbors = vertexToFaceMap.neighbors();
  const auto adjFacesCount = vertexToFaceMap.neighborCount(vertex0);
  const auto startIndex = vertexToFaceMap.neighborsStartIndex(vertex0);
  if (!adjFacesCount) {
    predictions.resize(0);
    return;
  }

  const auto endIndex = startIndex + adjFacesCount;
  std::vector<int32_t> adjVertices(2 * adjFacesCount, -1);
  std::vector<int32_t> priorities(2 * adjFacesCount, 0);
  int32_t adjVertexCount = 0;
  for (int32_t i = startIndex; i < endIndex; ++i) {
    const auto faceIndex = neighbors[i];
    const auto faceDegree =
      facesStartIndices[faceIndex + 1] - facesStartIndices[faceIndex];
    bool vertex1InFace = false;
    int32_t v0;
    for (int32_t v = 0; v < faceDegree; ++v) {
      const auto vertexIndex = geomCtx->vertexIndex(faceIndex, v);
      vertex1InFace |= vertexIndex == vertex1;
      if (vertexIndex == vertex0){
        v0 = v;
      }
    }

    const auto va = (v0 + 1) % faceDegree;
    const auto vb = (v0 + faceDegree - 1) % faceDegree;
    const auto aVertex = geomCtx->vertexIndex(faceIndex, va);
    const auto bVertex = geomCtx->vertexIndex(faceIndex, vb);
    // The following two are useful when vertex1 is a boundary vertex.
    const bool aVertexIsVertex1 = aVertex == vertex1;
    const bool bVertexIsVertex1 = bVertex == vertex1;

    auto endIt = adjVertices.begin() + adjVertexCount;
    auto it = std::find(adjVertices.begin(), endIt, aVertex);
    if (it == endIt) {
      priorities[adjVertexCount] += !vertex1InFace;
      priorities[adjVertexCount] -= aVertexIsVertex1;
      adjVertices[adjVertexCount++] = aVertex;
      ++endIt;
    } else {
      const auto idx = std::distance(adjVertices.begin(), it);
      priorities[idx] -= vertex1InFace;
    }

    it = std::find(adjVertices.begin(), endIt, bVertex);
    if (it == endIt) {
      priorities[adjVertexCount] += !vertex1InFace;
      priorities[adjVertexCount] -= bVertexIsVertex1;
      adjVertices[adjVertexCount++] = bVertex;
    } else {
      const auto idx = std::distance(adjVertices.begin(), it);
      priorities[idx] -= vertex1InFace;
    }
  }

  if (vertex2 >= 0) {
    assert(vertex1 >= 0);
    const auto& positions = _attrCtx.positions();
    const auto& pos0 = positions[vertex0];
    const auto& pos1 = positions[vertex1];
    const auto& pos2 = positions[vertex2];
    const auto angle0 =
      computeApproximateDiamondAngle(pos0 - pos1, pos2 - pos1);
    for (int32_t i = 0; i < adjVertexCount; ++i) {
      if (priorities[i] < 1) {
        continue;
      }
      const auto& pos = positions[adjVertices[i]];
      const auto angle =
        computeApproximateDiamondAngle(pos - pos0, pos1 - pos0);
      if (angle >= angle0 - 2 && angle <= angle0 + 2){
        priorities[i] += 1;
      }
    }
  }

  std::vector<std::pair<int32_t, int32_t>> priorityVertex(adjVertexCount);
  for (int32_t i = 0; i < adjVertexCount; ++i) {
    priorityVertex[i] = {priorities[i], adjVertices[i]};
  }
  std::stable_sort(
    priorityVertex.begin(),
    priorityVertex.end(),
    [] (const auto& p, const auto& q) {
      return p.first > q.first;});

  predictions.resize(adjVertexCount);
  for (int32_t i = 0; i < adjVertexCount; ++i) {
    predictions[i] = priorityVertex[i].second;
  }
}

}  // namespace pmc
