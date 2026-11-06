/*
 * Copyright (c) 2025, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause
 * Clear License was not distributed with this source code in the LICENSE file,
 * you can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If
 * the Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */

#include <lib/private/geometry/pmGeometryDeduplicator.hpp>
#include <lib/private/pmUndirectedGraph.hpp>

#include <algorithm>
#include <unordered_map>

namespace pmc {

template <typename T>
void
GeometryDeduplicator::computeVertexParents(
  const ArrayBuffer& positions,
  const GeometryContext& geomCtx,
  std::vector<int32_t>& vertexParents)
{
  vertexParents.resize(positions.vectorCount);
  struct PositionHasher {
    size_t operator()(int32_t posIndex) const
    {
      HashVec<T, 3> hashVec;
      const auto& pos = positions.vectorAtIndex<T>(posIndex);
      return hashVec({pos[0], pos[1], pos[2]});
    }
    const ArrayBuffer& positions;
  };
  struct PositionEqual {
    size_t operator()(int32_t a, int32_t b) const
    {
      const T* valA = positions.vectorAtIndex<T>(a);
      const T* valB = positions.vectorAtIndex<T>(b);

      return valA[0] == valB[0] && valA[1] == valB[1] && valA[2] == valB[2];
    }
    const ArrayBuffer& positions;
  };
  std::unordered_map<int32_t, int32_t, PositionHasher, PositionEqual> map(
    0, PositionHasher {positions}, PositionEqual {positions});

  for (int32_t p = 0; p < positions.vectorCount; ++p) {
    auto it = map.find(p);
    if (it == map.end()) {
      map[p] = p;
      vertexParents[p] = p;
    } else {
      vertexParents[p] = it->second;
    }
  }
}

bool
GeometryDeduplicator::deduplicatePositions(
  const GeometryMeshpart& meshPart,
  GeometryContext& geomCtx)
{
  const auto& indices = geomCtx.indices();
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto vertexCount = geomCtx.positions().size();
  const auto faceCount = geomCtx.codedFaceCount();
  const auto indexCount = geomCtx.codedIndexCount();

  std::vector<int32_t> vertexParents;
  if (meshPart.buffers.unquantizedPositions.data != nullptr) {
    computeVertexParents<double>(
      meshPart.buffers.unquantizedPositions, geomCtx, vertexParents);
  } else {
    computeVertexParents<int32_t>(
      meshPart.buffers.positions, geomCtx, vertexParents);
  }

  struct Edge {
    int32_t sourceVi;
    int32_t sinkVi;
    int32_t fi;
  };
  Adjacency<Edge> parentVertexToBoundaryEdge;
  parentVertexToBoundaryEdge.init(vertexCount);

  Adjacency<Edge> vertexToEdge;
  vertexToEdge.init(vertexCount);

  // Graph storing pairs of vertices that are not allowed to be merged.
  // In general, we don't allow two vertices to be merged when they are on the same face
  // which would result in a degenerate connectivity.
  UndirectedGraph forbiddenPairs;
  forbiddenPairs.init(vertexCount);

  for (int32_t fi = 0; fi < faceCount; ++fi) {
    const int32_t i0 = facesStartIndices[fi];
    const int32_t i1 = facesStartIndices[fi + 1];
    // Process every edge of the face.
    for (int32_t i = i0; i < i1; ++i) {
      // Two edges connected to the vertex.
      vertexToEdge.incrementNeighborCount(indices[i], 1);
      const int32_t parentVertexIndex = vertexParents[indices[i]];
      parentVertexToBoundaryEdge.incrementNeighborCount(parentVertexIndex);

      // Init forbidden pairs.
      for (int32_t j = i + 1; j < i1; ++j) {
        if (indices[i] == indices[j]) {
          // The two vertices are already degenerate, ignore the pair.
          continue;
        }
        // We need to insert edge only if the two vertices are mapped
        // to the same spatial position (otherwise they wouldn't be
        // merged anyway).
        if (vertexParents[indices[j]] == parentVertexIndex) {
          forbiddenPairs.addEdge(indices[i], indices[j]);
        }
      }
    }
  }
  vertexToEdge.updateShift();
  parentVertexToBoundaryEdge.updateShift();
  for (int32_t fi = 0; fi < faceCount; ++fi) {
    const int32_t i0 = facesStartIndices[fi];
    const int32_t i1 = facesStartIndices[fi + 1];

    // Process every outgoing edge of the face.
    for (int32_t i = i0; i < i1; ++i) {
      const int32_t sourceI = i == i0 ? i1 - 1 : i - 1;
      Edge e;
      e.sourceVi = indices[sourceI];
      e.sinkVi = indices[i];
      e.fi = fi;
      if (e.sourceVi != e.sinkVi) {
        vertexToEdge.addNeighbor(indices[sourceI], e);
      }
    }
  }

  // Find which edges are on the boundary.
  const auto& neighbors = vertexToEdge.neighbors();

  for (int32_t vi = 0; vi < vertexCount; ++vi) {
    const int32_t n0 = vertexToEdge.neighborsStartIndex(vi);
    const int32_t n1 = vertexToEdge.neighborsEndIndex(vi);
    const int32_t nCount = n1 - n0;
    for (int32_t ni = n0; ni < n1; ++ni) {
      const Edge nEdge = neighbors[ni];
      const int32_t nVertexIndex = nEdge.sinkVi;
      if (vertexParents[vi] == vertexParents[nVertexIndex]) {
        // Don't process edges degenerate in the spatial domain.
        continue;
      }
      const int32_t nn0 = vertexToEdge.neighborsStartIndex(nVertexIndex);
      const int32_t nn1 = vertexToEdge.neighborsEndIndex(nVertexIndex);
      bool isBoundary = true;
      for (int32_t nni = nn0; nni < nn1; ++nni) {
        const Edge nSinkEdge = neighbors[nni];
        const int32_t nSinkVertexIndex = nSinkEdge.sinkVi;
        if (nSinkVertexIndex == vi) {
          isBoundary = false;
          break;
        }
      }
      if (isBoundary) {
        Edge e;
        e.sourceVi = vi;
        e.sinkVi = nVertexIndex;
        e.fi = nEdge.fi;
        parentVertexToBoundaryEdge.addNeighbor(vertexParents[vi], e);
      }
    }
  }

  std::vector<int32_t> vertexMap(vertexCount);
  std::generate(
    vertexMap.begin(), vertexMap.end(), [n = 0]() mutable { return n++; });
  auto mappedIndex = [&vertexMap](int32_t v) {
    int32_t vm = vertexMap[v];
    while (vm != v) {
      v = vm;
      vm = vertexMap[v];
    }
    return vm;
  };
  auto mapVertices = [&vertexMap, &mappedIndex,
                      &forbiddenPairs](const int32_t v0, const int32_t v1) {
    const int32_t v0Mapped = mappedIndex(v0);
    const int32_t v1Mapped = mappedIndex(v1);
    const int32_t vTarget = std::min(v0Mapped, v1Mapped);
    vertexMap[v0Mapped] = vTarget;
    vertexMap[v1Mapped] = vTarget;

    // Update forbidden pairs (collapse merged nodes).
    // After the collapse, the `vTarget` will contain all edges from v0 and v1.
    if (v0Mapped != vTarget) {
      forbiddenPairs.collapseNodes(v0Mapped, vTarget);
    }
    if (v1Mapped != vTarget) {
      forbiddenPairs.collapseNodes(v1Mapped, vTarget);
    }
  };

  auto checkVertexPair = [&mappedIndex, &forbiddenPairs](
                           const int32_t v0, const int32_t v1) {
    const int32_t mappedV0 = mappedIndex(v0);
    const int32_t mappedV1 = mappedIndex(v1);
    // Check that the two vertices are not a forbidden pair.
    // Note that the forbidden pairs are bijective and we don't have to check v1->v0.
    return !forbiddenPairs.isConnectedTo(mappedV0, mappedV1);
  };
  auto checkBoundaryConnection =
    [&checkVertexPair](const Edge& eSrc, const Edge& eTarget) {
      return checkVertexPair(eSrc.sourceVi, eTarget.sinkVi)
        && checkVertexPair(eSrc.sinkVi, eTarget.sourceVi);
    };

  const auto& boundaryEdges = parentVertexToBoundaryEdge.neighbors();
  int32_t matchedBoundaryEdgesCount = 0;
  for (int32_t vi = 0; vi < vertexCount; ++vi) {
    const int32_t parentVertexIndex = vertexParents[vi];
    if (parentVertexIndex != vi) {
      continue;
    }
    const int32_t n0 = parentVertexToBoundaryEdge.neighborsStartIndex(vi);
    const int32_t n1 = parentVertexToBoundaryEdge.neighborsEndIndex(vi);
    for (int32_t ni = n0; ni < n1; ++ni) {
      const auto& e = boundaryEdges[ni];
      const int32_t nParentVertexIndex = vertexParents[e.sinkVi];
      const int32_t nn0 =
        parentVertexToBoundaryEdge.neighborsStartIndex(nParentVertexIndex);
      const int32_t nn1 =
        parentVertexToBoundaryEdge.neighborsEndIndex(nParentVertexIndex);
      bool isBoundary = true;
      int32_t matchedEdgesCount = 0;
      Edge matchedEdge;
      for (int32_t nni = nn0; nni < nn1; ++nni) {
        const Edge& nOtherEdge = boundaryEdges[nni];
        const int32_t nSinkParentVertexIndex =
          vertexParents[nOtherEdge.sinkVi];
        if (
          e.fi != nOtherEdge.fi
          && nSinkParentVertexIndex == parentVertexIndex) {
          // Ensure connecting the boundary edges would not cause any degenerate faces.
          if (
            !checkBoundaryConnection(e, nOtherEdge)
            || !checkBoundaryConnection(nOtherEdge, e)) {
            continue;
          }
          matchedEdge = nOtherEdge;
          matchedEdgesCount++;
          if (matchedEdgesCount > 1) {
            break;
          }
        }
      }
      if (matchedEdgesCount == 1) {
        matchedBoundaryEdgesCount++;
        mapVertices(e.sourceVi, matchedEdge.sinkVi);
        mapVertices(e.sinkVi, matchedEdge.sourceVi);
      }
    }
  }
  if (matchedBoundaryEdgesCount == 0) {
    // No positions were deduplicated.
    return false;
  }

  // >0.1% of the edges must be deduplicated otherwise we don't apply it.
  if (matchedBoundaryEdgesCount < indexCount / 1000) {
    return false;
  }
  int32_t posCount = 0;
  std::vector<int32_t> indexMap(vertexMap.size());
  std::vector<GVec> dedupPositions;
  std::vector<int32_t> dedupIndices;
  dedupPositions.resize(vertexMap.size());
  for (int32_t i = 0; i < vertexMap.size(); ++i) {
    const int32_t target = mappedIndex(i);
    if (target == i) {
      indexMap[i] = posCount;
      dedupPositions[posCount] = geomCtx.position(i);
      posCount++;
    } else {
      indexMap[i] = indexMap[target];
    }
  }

  dedupPositions.resize(posCount);
  dedupIndices.resize(indices.size());
  for (int32_t i = 0; i < indices.size(); ++i) {
    const int32_t srcIndex = indices[i];
    const int32_t targetIndex = indexMap[srcIndex];
    dedupIndices[i] = targetIndex;
  }
  geomCtx.setDeduplicatedGeometry(std::move(dedupPositions), std::move(dedupIndices));
  return true;
}

}  // namespace pmc
