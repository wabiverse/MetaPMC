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

#include <lib/private/geometry/pmGeometryCodingContext.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>

#include <lib/public/pmc/pmEncoder.hpp>

#include <algorithm>

namespace pmc {

Error
GeometryEncodingContext::init()
{
  faceVertices.reserve(256);
  incidentFacesInfo.reserve(64);
  ffanStartIndices.reserve(64);
  ffanFaceIndices.reserve(64);
  return GeometryDecodingContext::init();
}

Error
GeometryDecodingContext::init()
{
  sliceCounter = 0;
  vertexCounter = 0;
  faceCounter = 0;
  indexCounter = 0;
  sliceInitVertices.clear();
  sliceInitFaces.clear();
  ffanFaceDegrees.reserve(16);
  ffanVertices.reserve(32);
  ffanVertexStates.reserve(32);
  accurateResidualHistory.init();
  return Error::OK;
}

Error 
GeometryDecodingContext::initVectors(const int32_t vertexCount)
{
  vertexNeighborhood.assign(vertexCount, VertexNeighborhoodInfo());
  runningVertexDegrees.assign(vertexCount, 0);
  runningVertexNeighbors.assign(vertexCount, {-1, -1, -1, -1, -1, -1});
  return Error::OK;
}

void 
GeometryDecodingContext::updateVertexNeighbors(
  const int32_t vertexIndex, 
  const int32_t faceIndex,
  const int32_t faceDegree)
{
  assert(!runningVertexDegrees.empty());
  auto& vertexDegree = runningVertexDegrees[vertexIndex];
  const auto visitedFaceCount = std::abs(vertexDegree);
  if (visitedFaceCount < 6 && !runningVertexNeighbors.empty()) {
    // Only the first 6 visited incident faces are stored.
    runningVertexNeighbors[vertexIndex][visitedFaceCount] = faceIndex;
  }
  if (vertexDegree < 0) {
    --vertexDegree;
  } else {
    ++vertexDegree;
    if (faceDegree != 4) {
      // Not a quad, so change vertexDegree to be negative.
      vertexDegree = -vertexDegree;
    }
  }
}
void
GeometryDecodingContext::updateNeighborhoodInfo(const int32_t pivot)
{
  {
    const auto currVertex = ffanVertices[0];
    const auto leftVertex = ffanVertices[1];
    auto& currInfo = vertexNeighborhood[currVertex];
    currInfo.left = leftVertex;
    currInfo.lpivot = pivot;
  }
  
  const auto ffanVertexCount = ffanVertices.size();
  const auto ffanVertexCountMinusOne = ffanVertexCount - 1;
  {
    const auto currVertex = ffanVertices[ffanVertexCountMinusOne];
    const auto rightVertex = ffanVertices[ffanVertexCountMinusOne - 1];
    auto& currInfo = vertexNeighborhood[currVertex];
    currInfo.right = rightVertex;
    currInfo.rpivot = pivot;
  }
  
  for (int32_t i = 1; i < ffanVertexCountMinusOne; ++i) {
    const auto currVertex = ffanVertices[i];
    const auto leftVertex = ffanVertices[i + 1];
    const auto rightVertex = ffanVertices[i - 1];
    auto& currInfo = vertexNeighborhood[currVertex];
    if (currInfo.left < 0 && currInfo.right < 0) {
      // The left and right of currInfo have not been set before
      // (i.e. currVertex is a new vertex), so we set them here.
      currInfo.left = leftVertex;
      currInfo.lpivot = pivot;
      currInfo.right = rightVertex;
      currInfo.rpivot = pivot;
    } else if (currInfo.left >= 0 && currInfo.left != rightVertex) {
      // The left of currInfo has been set, but it's different from
      // rightVertex, so we use rightVertex to set currInfo.right.
      currInfo.right = rightVertex;
      currInfo.rpivot = pivot;
    } else if (currInfo.right >= 0 && currInfo.right != leftVertex) {
      // The right of currInfo has been set, but it's different from
      // leftVertex, so we use leftVertex to set currInfo.left.
      currInfo.left = leftVertex;
      currInfo.lpivot = pivot;
    } else {
      if (currInfo.left == rightVertex) {
        // The left of currInfo has been set, but it equals to rightVertex,
        // so we reset currInfo.left and currInfo.lpivot.
        currInfo.left = -1;
        currInfo.lpivot = -1;
      }
      if (currInfo.right == leftVertex) {
        // The right of currInfo has been set, but it equals to leftVertex,
        // we reset currInfo.right and currInfo.rpivot.
        currInfo.right = -1;
        currInfo.rpivot = -1;
      }
    }
  }
}

void
GeometryDecodingContext::computeWithinParaPredictors(
  const int32_t pivot,
  const int32_t config,
  GeometryContext& geomCtx)
{
  if (geomCtx.meshFaceType() == MeshFaceType::TRIANGULAR) {
    return;
  }
  auto& pred0 = geomCtx.vertexPredictionNeighborhoods0();
  auto& predInfo = geomCtx.vertexPredInfo();
  const auto ffanSize = int32_t(ffanFaceDegrees.size());
  if (config == TFAN_CONFIG3 || config == TFAN_CONFIG5) {
    // Reverse order.
    const auto ffanSizeMinus1 = ffanSize - 1;
    const auto ffanVertexCountMinusOne = int32_t(ffanVertices.size()) - 1;
    for (int32_t v = ffanVertexCountMinusOne, f = ffanSizeMinus1; f >= 0; --f) {
      const auto faceDegree = ffanFaceDegrees[f];
      const auto faceVertexCount = faceDegree - 1 - bool(f != ffanSizeMinus1);
      if (faceDegree == 4) {
        for (int32_t i = 0; i < faceVertexCount; ++i, --v) {
          if (ffanVertexStates[v]) {
            const auto vertex = ffanVertices[v];
            bool withinPara = true;
            const auto remainFaceVertexCount = faceVertexCount - i;
            for (int32_t j = 1; j < remainFaceVertexCount; ++j) {
              withinPara &=
                !ffanVertexStates[v - j] && ffanVertices[v - j] != vertex;
            }
            if (withinPara) {
              predInfo[vertex] = 1;
              if (f != ffanSizeMinus1) {
                if (i == 0) {
                  pred0[vertex] = 
                    Vec3<int32_t>(ffanVertices[v + 1], ffanVertices[v - 1], pivot);
                } else if (i == 1) {
                  pred0[vertex] = 
                    Vec3<int32_t>(pivot, ffanVertices[v + 1], ffanVertices[v + 2]);
                }
              } else {
                if (i == 0) {
                  pred0[vertex] = 
                    Vec3<int32_t>(pivot, ffanVertices[v - 1], ffanVertices[v - 2]);
                } else if (i == 1) {
                  pred0[vertex] = 
                    Vec3<int32_t>(ffanVertices[v + 1], ffanVertices[v - 1], pivot);
                } else if (i == 2) {
                  pred0[vertex] = 
                    Vec3<int32_t>(pivot, ffanVertices[v + 1], ffanVertices[v + 2]);
                }
              }
            }
          }
        }
      } else {
        v -= faceVertexCount;
      }
    }
  } else {
    for (int32_t v = 0, f = 0; f < ffanSize; ++f) {
      const auto faceDegree = ffanFaceDegrees[f];
      const auto faceVertexCount = faceDegree - 1 - bool(f);
      if (faceDegree == 4) {
        // Apply within-parallelogram predictions to
        // vertices incident to a quad face only.
        for (int32_t i = 0; i < faceVertexCount; ++i, ++v) {
          if (ffanVertexStates[v]) {
            const auto vertex = ffanVertices[v];
            bool withinPara = true;
            const auto remainFaceVertexCount = faceVertexCount - i;
            // Look ahead to check if all other vertices 
            // in the quad face have been visited.
            for (int32_t j = 1; j < remainFaceVertexCount; ++j) {
              withinPara &=
                !ffanVertexStates[v + j] && ffanVertices[v + j] != vertex;
            }
            if (withinPara) {
              predInfo[vertex] = 1;
              if (f) {
                if (i == 0) {
                  pred0[vertex] = 
                    Vec3<int32_t>(ffanVertices[v - 1], ffanVertices[v + 1], pivot);
                } else if (i == 1) {
                  pred0[vertex] = 
                    Vec3<int32_t>(pivot, ffanVertices[v - 1], ffanVertices[v - 2]);
                }
              } else {
                if (i == 0) {
                  pred0[vertex] = 
                    Vec3<int32_t>(pivot, ffanVertices[v + 1], ffanVertices[v + 2]);
                } else if (i == 1) {
                  pred0[vertex] = 
                    Vec3<int32_t>(ffanVertices[v - 1], ffanVertices[v + 1], pivot);
                } else if (i == 2) {
                  pred0[vertex] = 
                    Vec3<int32_t>(pivot, ffanVertices[v - 1], ffanVertices[v - 2]);
                } 
              }
            }
          }
        }
      } else {
        v += faceVertexCount;
      }
    }
  }
}

void
GeometryDecodingContext::computeQuadTrominoPredictors(
  const int32_t pivot, GeometryContext& geomCtx)
{
  // Return if there are no 4 visited incident quad faces of the pivot.
  if (runningVertexDegrees[pivot] != 4) {
    return;
  }

  // Find quads F2 and F0 in the quad tromino, where quad F3 is the final quad
  // of the polygon fan. The desired quads F2 and F0 are the neighbors of quad F3
  // across edges (p)-(o) and (n)-(o). At this point we know that all quads
  // share the pivot vertex (o), so the search tries to find faces F2 and F0
  // by matching vertices (p) and (n), respectively. Failing to find a match or
  // finding more than one match for F2 or F0 indicates that quad tromino F2-F3-F0 
  // is non-manifold, in which case quad tromino prediction is disabled for the
  // current polygon fan.
  //
  //      |       |              F3  - The final face of the fan.
  //   --(a)-----(b)--
  //      |       |              [t] - Vertex being encoded.
  //      |  F2   |  F1   |      (o) - Pivot vertex of the fan.
  //   --(p)-----(o)-----(d)--   
  //      |       |       |
  //      |  F3   |  F0   |      
  //   --[t]-----(n)-----(c)--   
  //      |       |       |      
  //
  const auto& neighborFaces = runningVertexNeighbors[pivot];
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto& indices = geomCtx.indices();
  const auto ffanVertexCount = ffanVertices.size();

  assert(ffanVertices.size() >= 2);
  const auto tVertex = ffanVertices[ffanVertices.size() - 2];

  // pred0 is within-parallelogram prediction
  const auto& pred0 = geomCtx.vertexPredictionNeighborhood0(tVertex);

  const auto pVertex = pred0[0];
  const auto nVertex = pred0[1];

  assert(pivot == pred0[2]);
  assert(pVertex == ffanVertices[ffanVertexCount - 3]);
  assert(nVertex == ffanVertices[ffanVertexCount - 1]);

  int32_t aVertex, bVertex, cVertex, dVertex;

  const auto f3 = neighborFaces[3];
  const auto f3startIndex = facesStartIndices[f3];
  assert(indices[f3startIndex] == pivot);
  assert(indices[f3startIndex + 1] == pVertex);
  assert(indices[f3startIndex + 2] == tVertex);
  assert(indices[f3startIndex + 3] == nVertex);

  // f2idx is the index of F2 in neighborFaces.
  int32_t f2idx = -1;
  // Mostly likely, F2 is neighborFaces[2], 
  // so we start from fidx = 2 to loop neighborFaces to find F2.
  for (int32_t fidx = 2; fidx > -1; --fidx) {
    const auto f2 = neighborFaces[fidx];
    const auto* fi = indices.data() + facesStartIndices[f2];
    // Find pivot index in face.
    const auto rot = std::distance(fi, std::find(fi, fi + 4, pivot));
    // Check whether this face is F2 by matching vertex (p).
    if (fi[(rot + 3) % 4] == pVertex) {
      f2idx = fidx;
      aVertex = fi[(rot + 2) % 4];
      bVertex = fi[(rot + 1) % 4];
      break;
    }
  }
  if (f2idx < 0) {
    // F2 not found.
    return;
  }

   // f0idx is the index of F0 in neighborFaces.
  int32_t f0idx = -1;
  for (int32_t fidx = 0; fidx < 3; ++fidx) {
    if (fidx == f2idx) continue;
    const auto f0 = neighborFaces[fidx];
    const auto* fi = indices.data() + facesStartIndices[f0];
    const auto rot = std::distance(fi, std::find(fi, fi + 4, pivot));
    // Check whether this face is F0 by matching vertex (n).
    if (fi[(rot + 1) % 4] == nVertex) {
      f0idx = fidx;
      cVertex = fi[(rot + 2) % 4];
      dVertex = fi[(rot + 3) % 4];
      break;
    }
  }
  if (f0idx < 0) {
    // F0 not found.
    return;
  }

  geomCtx.vertexPredInfo(tVertex) = 2;
  auto& pred1 = geomCtx.vertexPredictionNeighborhood1(tVertex);
  auto& pred2 = geomCtx.vertexPredictionNeighborhood2(tVertex);
  pred1 = Vec3<int32_t>(pivot, nVertex, dVertex);
  pred2 = Vec3<int32_t>(aVertex, bVertex, cVertex);
}

void GeometryDecodingContext::computeHexagonPredictors(
  const int32_t pivot,
  GeometryContext& geomCtx) {
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto& indices = geomCtx.indices();

  // The hexagon prediction is used if vertex neighborhood forms a hexagon of
  // triangles, that is when the pivot vertex is surrounded by six triangular
  // faces. In non-manifold meshes it is possible that the actual
  // pivot degree is higher than the running pivot degree. However, additional
  // neighbor faces will not share any edges with the running neighbors, and
  // in such case hexagon prediction may still be used.
  if (
    sliceInfo.quadDominated || runningVertexDegrees.empty()
    || runningVertexDegrees[pivot] != -6) {
    return;
  }

  assert(ffanVertices.size() >= 2);
  const auto vertexT = ffanVertices[ffanVertices.size() - 2];

  const auto& pred1 = geomCtx.vertexPredictionNeighborhoods1();

  const auto vertexA = pred1[vertexT][1];
  const auto vertexB = pred1[vertexT][2];
  int32_t vertexC = -1;

  for (const auto faceIndex : runningVertexNeighbors[pivot]) {
    assert(faceIndex >= 0);
    const auto index0 = facesStartIndices[faceIndex];
    const auto index1 = facesStartIndices[faceIndex + 1];
    const auto faceDegree = index1 - index0;
    if (faceDegree != 3) {
      return;
    }

    for (int j = 0; j < 3; ++j) {
      if (
        indices[index0 + j] == pivot
        && indices[index0 + (j + 1) % 3] == vertexB) {
        vertexC = indices[index0 + (j + 2) % 3];
        break;
      }
    }
  }

  if (vertexC < 0) {
    return;
  }

  // Find triangles A, B, C and vertices (a), (b), (c) in the hexagon. Vertices
  // (d) and (e) are already available in the pred0[pivot] neighborhood.
  //
  //        \ /   \ /         F  - The final face of the polygon fan.
  //      --(d)---(c)--
  //        / \ D / \        [t] - Vertex being encoded.
  //     \ / E \ / C \ /     (o) - Pivot vertex of the polygon fan.
  //   --(e)---(o)---(b)--   (a) - The final vertex of the polygon fan.
  //     / \ F / \ B / \
  //        \ / A \ /              pred0 = [(o) (e) (d)]
  //      --[t]---(a)--            pred1 = [(o) (a) (b)]
  //        / \   / \              pred2 = [(a) (b) (c)]
  //

  // Populate prediction neighborhood.
  auto& pred2 = geomCtx.vertexPredictionNeighborhoods2();
  pred2[vertexT] = Vec3<int32_t>(vertexA, vertexB, vertexC);
  geomCtx.vertexPredInfo()[vertexT] = 3;
}

void
GeometryDecodingContext::computePredictors(
  const int32_t pivot,
  const int32_t config,
  GeometryContext& geomCtx)
{
  computeWithinParaPredictors(pivot, config, geomCtx);
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  const auto effanVertexCountMinusTwo = ffanVertexCount - 2;
  auto& pred0 = geomCtx.vertexPredictionNeighborhoods0();
  auto& pred1 = geomCtx.vertexPredictionNeighborhoods1();
  if (
    config == TFAN_CONFIG0 || config == TFAN_CONFIG1
    || config == TFAN_CONFIG2) {
    const auto& pinfo = vertexNeighborhood[pivot];
    Vec3<int32_t> p0(pivot, pinfo.right, pinfo.rpivot);
    for (int32_t i = 1; i < ffanVertexCount; ++i) {
      const auto v = ffanVertices[i];
      if (ffanVertexStates[i] == 1 && pred0[v][0] == -1) {
        pred0[v] = p0;
      }
      p0[2] = p0[1];
      p0[1] = v;
    }
    if (ffanVertexStates[effanVertexCountMinusTwo] && config == TFAN_CONFIG0) {
      computeQuadTrominoPredictors(pivot, geomCtx);
      const auto v = ffanVertices[effanVertexCountMinusTwo];
      // If neither within-parallelogram, nor quad tromino predictions are
      // available, then try hexagon prediction and also set pred1[v].
      if (!geomCtx.vertexPredInfo(v)) {
        pred1[v] = Vec3<int32_t>(pivot, pinfo.left, pinfo.lpivot);
        computeHexagonPredictors(pivot, geomCtx);
      }
    }
  } else if (config == TFAN_CONFIG3 || config == TFAN_CONFIG5) {
    const auto& pinfo = vertexNeighborhood[pivot];
    Vec3<int32_t> p0(pivot, pinfo.left, pinfo.lpivot);
    for (int32_t i = effanVertexCountMinusTwo; i >= 0; --i) {
      const auto v = ffanVertices[i];
      if (ffanVertexStates[i] == 1 && pred0[v][0] == -1) {
        pred0[v] = p0;
      }
      p0[2] = p0[1];
      p0[1] = v;
    }
  } else {  // TFAN_CONFIG4, TFAN_CONFIG6, TFAN_CONFIG7, TFAN_CONFIG8
    Vec3<int32_t> p0(pivot, -1, -1);
    for (int32_t i = 0; i < ffanVertexCount; ++i) {
      const auto v = ffanVertices[i];
      if (ffanVertexStates[i] == 1 && pred0[v][0] == -1) {
        pred0[v] = p0;
      }
      p0[2] = p0[1];
      p0[1] = v;
    }
  }
}

void
GeometryDecodingContext::updateLast2RegEdgesDirection(
  const int32_t currentRegEdgesDirection)
{
  assert(currentRegEdgesDirection == 0 || currentRegEdgesDirection == 1);
  last2RegEdgesDirection =
    (last2RegEdgesDirection >> 1) | (currentRegEdgesDirection << 1);
  assert(last2RegEdgesDirection >= 0 && last2RegEdgesDirection < 4);
}

}  // namespace pmc
