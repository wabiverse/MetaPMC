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

#include <lib/private/pmConnectivityRegularizer.hpp>

#include <algorithm>

namespace pmc {

Error
ConnectivityRegularizer::doRegularization(
  const ConnectivityRegularizationEncodingParameters& params,
  const GeometryMeshpart& geometryMeshpart,
  GeometryContext& ctx,
  SurfaceStats* stats) {
  const auto& originalIndices = ctx.originalIndices();
  const auto& originalFacesStartIndices = ctx.originalFacesStartIndices();
  auto& indices = ctx.indices();
  auto& facesStartIndices = ctx.facesStartIndices();
  auto& irregularEdges = ctx.irregularEdges();

  // Skip CR if mesh surface statistics are not collected and mesh will not be
  // regularized (cannot be regularized as quad-only mesh or CR is disabled).
  const auto mode = params.mode;
  const bool canRegularize = ctx.connectivityRegularized();
  if (!stats && !canRegularize) {
    return Error::OK;
  }

  // Create a corner table.
  CornerTable ct;
  const auto status =
    ct.init(indices, facesStartIndices, nullptr, ctx.reconVertexCount());
  if (status != Error::OK) {
    return status;
  }

  // Initialize CR and disable regularization if all edges are seams.
  std::queue<Quad> quads;
  ConnectivityRegularizer cr(params, ct, ctx, quads);
  const auto allSeamEdges = cr.init(geometryMeshpart);
  if (allSeamEdges && !stats) {
    disableRegularization(ctx);
    return Error::OK;
  }

  // Compute surface sharpness.
  if (stats) {
    stats->sharpness = cr.computeSurfaceSharpness();
  }

  // Visit triangle corners.
  bool undo = false;
  for (int32_t ci = 0; ci < ct.cornerCount(); ci++) {
    if (cr.isFaceVisited(ci)) {
      continue;
    }

    Quad quad;
    if (cr.isRectangle(ci, quad)) {
      // Push the quad into the queue.
      quads.push(quad);
    }

    // Process all quads in the queue.
    while (!quads.empty()) {
      // Get the next quad from the queue.
      const Quad quad = quads.front();
      quads.pop();

      // Process the quad and add its neighbor quads to the queue.
      cr.processQuad(quad);
    }

    // Complete surface traversal (don't break early), unless in adaptive mode.
    if (undo || mode != ConnectivityRegularizationMode::ADAPTIVE) {
      continue;
    }

    // Break early and set undo regularization if any of these conditions hold:
    // 1. Insufficient number of quads are detected in the mesh.
    // 2. Too many quad diagonals could not be removed as attribute seam edges.
    constexpr int32_t kCornersPerQuad = 6;
    const auto cornersNonQuad = ci - kCornersPerQuad * cr._quadCount;
    const int64_t maxNonQuadPercent = 100 - params.quadMinCountPercent;
    const int64_t maxSeamQuadPercent = params.quadMaxIrregularSeamCountPercent;
    if (100l * cornersNonQuad > maxNonQuadPercent * ct.cornerCount() ||
        100l * cr._seamQuadCount > maxSeamQuadPercent * cr._quadCount) {
      undo = true;
      if (!stats) {
        break;
      }
    }
  }

  // Compute surface regularity statistic.
  if (stats) {
    stats->regularity = cr.computeSurfaceRegularity();
    if (!canRegularize) {
      return Error::OK;
    }
  }

  // Set undo regularization if there are too few rectangular quads.
  const auto removedEdgeCount = int32_t(irregularEdges.size());
  const auto rectMinCountPercent = int64_t(params.rectMinCountPercent);
  if (!undo && mode == ConnectivityRegularizationMode::ADAPTIVE &&
      100l * cr._rectCount < rectMinCountPercent * removedEdgeCount) {
    undo = true;
  }

  // Set undo regularization if no edges were removed.
  if (removedEdgeCount == 0) {
    undo = true;
  }

  // Undo regularization if needed.
  if (undo) {
    indices = originalIndices;
    facesStartIndices = originalFacesStartIndices;
    disableRegularization(ctx);
    return Error::OK;
  }

  // Update connectivity based on detected quads.
  ConnectivityRegularizer::updateConnectivity(ctx);
  return Error::OK;
}

void ConnectivityRegularizer::updateConnectivity(GeometryContext& ctx) {
  const auto& originalIndices = ctx.originalIndices();
  const auto& originalFacesStartIndices = ctx.originalFacesStartIndices();
  auto& indices = ctx.indices();
  auto& facesStartIndices = ctx.facesStartIndices();
  auto& geomInfo = ctx.geometryMeshpartInfo();
  auto& irregularEdges = ctx.irregularEdges();
  auto& triangleToQuad = ctx.triangleToQuad();
  auto& regularizedEdges = ctx.regularizedEdges();

  auto hasTriangles = false;
  auto faceCounter = int32_t(irregularEdges.size());
  std::fill(regularizedEdges.begin(), regularizedEdges.begin() + faceCounter, 0);
  for (int32_t faceIndex = 0; faceIndex < ctx.reconFaceCount(); ++faceIndex) {
    if (triangleToQuad[faceIndex] >= 0) {
      continue;
    }
    const auto i0 = facesStartIndices[faceCounter];
    const auto k0 = originalFacesStartIndices[faceIndex];
    const auto k1 = originalFacesStartIndices[faceIndex + 1];
    const auto faceDegree = k1 - k0;
    hasTriangles |= faceDegree == 3;
    std::copy(
      originalIndices.begin() + k0,
      originalIndices.begin() + k1,
      indices.begin() + i0);
    facesStartIndices[++faceCounter] =
      facesStartIndices[faceCounter] + faceDegree;
  }
  const auto indexCount = facesStartIndices[faceCounter];
  indices.resize(indexCount);
  facesStartIndices.resize(faceCounter + 1);
  regularizedEdges.resize(faceCounter);
  geomInfo.codedFaceCount = faceCounter;
  geomInfo.codedIndexCount = indexCount;
  if (geomInfo.faceType != MeshFaceType::POLYGONAL) {
    geomInfo.faceType = hasTriangles ?
      MeshFaceType::TRIANGULAR_QUADRILATERAL : MeshFaceType::QUADRILATERAL;
  }
}

void ConnectivityRegularizer::disableRegularization(GeometryContext& ctx) {
  ctx.regularizedEdges().clear();
  ctx.triangleToQuad().clear();
  ctx.irregularEdges().clear();
  ctx.originalFacesStartIndices().clear();
  ctx.originalIndices().clear();
  ctx.connectivityRegularized() = false;
  ctx.originalMeshpartInfo().connectivityRegularized = false;
}

Error ConnectivityRegularizer::doRegularization(
  const GeometryContext &geomCtx,
  CornerAttributeContext& cornerAttCtx) {
  if (!geomCtx.connectivityRegularized()) {
    return Error::OK;
  }
  const auto& irregularEdges = geomCtx.irregularEdges();
  const auto& triangleToQuad = geomCtx.triangleToQuad();
  const auto& originalFacesStartIndices = geomCtx.originalFacesStartIndices();
  auto& indices = cornerAttCtx.attributeIndices();
  auto& originalIndices = cornerAttCtx.attributeOriginalIndices();
  originalIndices = indices;
  int32_t indexCounter = 0;
  for (const auto& irregularEdge : irregularEdges) {
    // Rearrange vertex indices for triangular faces A and B, such that the
    // diagonal edge is removed resulting in quad face C. For example:
    //
    // Before:    (0)-----(3)   indices = [..., 3, 0, 1, ..., 3, 1, 2, ...]
    //             | a   / |                    ^^^^^^^       ^^^^^^^
    //             | A / B |                    face A        face B
    //             | /   b |
    //            (1)-----(2)
    //
    // After:     (0)-----(3)   indices = [..., 0, 1, 2, 3, ...]
    //             |       |                    ^^^^^^^^^^
    //             |   C   |                      face C
    //             |       |
    //            (1)-----(2)
    //
    const auto faceIndexA = irregularEdge[0];
    const auto faceIndexB = irregularEdge[2];
    const auto indexA0 = originalFacesStartIndices[faceIndexA];
    const auto indexB0 = originalFacesStartIndices[faceIndexB];
    const auto indexA = irregularEdge[1];
    const auto indexB = irregularEdge[3];
    const auto rotA = indexA - indexA0;
    const auto vertex0 = originalIndices[indexA];
    const auto vertex1 = originalIndices[indexA0 + (rotA + 1) % 3];
    const auto vertex3 = originalIndices[indexA0 + (rotA + 2) % 3];
    const auto vertex2 = originalIndices[indexB];

    indices[indexCounter + 0] = vertex0;
    indices[indexCounter + 1] = vertex1;
    indices[indexCounter + 2] = vertex2;
    indices[indexCounter + 3] = vertex3;
    indexCounter += 4;
  }

  const auto reconFaceCount = geomCtx.reconFaceCount();
  for (int32_t faceIndex = 0; faceIndex < reconFaceCount; ++faceIndex) {
    if (triangleToQuad[faceIndex] >= 0) {
      continue;
    }
    const auto k0 = originalFacesStartIndices[faceIndex];
    const auto k1 = originalFacesStartIndices[faceIndex + 1];
    std::copy(
      originalIndices.begin() + k0,
      originalIndices.begin() + k1,
      indices.begin() + indexCounter);
    indexCounter += k1 - k0;
  }
  assert(indexCounter == geomCtx.codedIndexCount());
  cornerAttCtx.attributeMeshpartInfo().indexCount = indexCounter;
  indices.resize(indexCounter);
  return Error::OK;
}

Error ConnectivityRegularizer::doRegularization(
  const GeometryContext &geomCtx,
  const int32_t dim,
  const ArrayBuffer& attValues,
  std::vector<int32_t>& attributes) {
  if (!geomCtx.connectivityRegularized()) {
    return Error::OK;
  }
  const auto& irregularEdges = geomCtx.irregularEdges();
  const auto& triangleToQuad = geomCtx.triangleToQuad();
  const auto reconFaceCount = geomCtx.reconFaceCount();
  attributes.resize(geomCtx.codedFaceCount() * dim);
  int32_t attCounter = 0;
  for (const auto& irregularEdge : irregularEdges) {
    const auto faceIndex = irregularEdge[0];
    const auto att = attValues.vectorAtIndex<int32_t>(faceIndex);
    for (int32_t k = 0; k < dim; ++k, ++attCounter) {
      attributes[attCounter] = att[k];
    }
  }
  for (int32_t faceIndex = 0; faceIndex < reconFaceCount; ++faceIndex) {
    if (triangleToQuad[faceIndex] >= 0) {
      continue;
    }
    const auto att = attValues.vectorAtIndex<int32_t>(faceIndex);
    for (int32_t k = 0; k < dim; ++k, ++attCounter) {
      attributes[attCounter] = att[k];
    }
  }
  return Error::OK;
}

Error ConnectivityRegularizer::undoRegularization(GeometryContext& ctx) {
  auto& indices = ctx.indices();
  auto& facesStartIndices = ctx.facesStartIndices();
  auto& meshpartInfo = ctx.geometryMeshpartInfo();
  auto& originalIndices = ctx.originalIndices();
  auto& originalFacesStartIndices = ctx.originalFacesStartIndices();
  auto& originalInfo = ctx.originalMeshpartInfo();
  const auto& regularizedEdges = ctx.regularizedEdges();
  const auto regEdgeCount = ctx.regEdgeCount();
  assert(ctx.reconFaceCount() == ctx.codedFaceCount() + regEdgeCount);
  assert(ctx.reconIndexCount() == ctx.codedIndexCount() + 2 * regEdgeCount);
  originalIndices.resize(ctx.reconIndexCount());
  originalFacesStartIndices.resize(ctx.reconFaceCount() + 1);
  originalFacesStartIndices[0] = 0;
  bool hasQuad = false;
  for (int32_t f0 = 0, f1 = 0; f1 < ctx.codedFaceCount(); ++f1) {
    const auto i0 = originalFacesStartIndices[f0];
    const auto k0 = facesStartIndices[f1];
    const auto k1 = facesStartIndices[f1 + 1];
    if (regularizedEdges[f1] < 0) {
      const auto faceDegree = k1 - k0;
      hasQuad |= (faceDegree == 4);
      std::copy(
        indices.begin() + k0,
        indices.begin() + k1,
        originalIndices.begin() + i0);
      originalFacesStartIndices[++f0] =
        originalFacesStartIndices[f0] + faceDegree;
      continue;
    }

    if (regularizedEdges[f1]) {
      // Add a diagonal edge between vertices 0 and 2 to separate
      // the quad face C into triangular faces A and B. For example:
      //
      // Before:     (0)-----(3)   indices = [..., 0, 1, 2, 3, ...]
      //              |       |                    ^^^^^^^^^^
      //              |   C   |                      face C
      //              |       |
      //             (1)-----(2)
      //
      // After:      (0)-----(3)   indices = [..., 0, 1, 2, ..., 0, 2, 3, ...]
      //              | \     |                    ^^^^^^^       ^^^^^^^
      //              | A \ B |                    face A        face B
      //              |     \ |
      //             (1)-----(2)
      //
      originalIndices[i0 + 0] = indices[k0 + 0];
      originalIndices[i0 + 1] = indices[k0 + 1];
      originalIndices[i0 + 2] = indices[k0 + 2];
      originalIndices[i0 + 3] = indices[k0 + 0];
      originalIndices[i0 + 4] = indices[k0 + 2];
      originalIndices[i0 + 5] = indices[k0 + 3];
    } else {
      // Add a diagonal edge between vertices 1 and 3 to separate
      // the quad face C into triangular faces A and B. For example:
      //
      // Before:     (0)-----(3)   indices = [..., 0, 1, 2, 3, ...]
      //              |       |                    ^^^^^^^^^^
      //              |   C   |                      face C
      //              |       |
      //             (1)-----(2)
      //
      // After:      (0)-----(3)   indices = [..., 0, 1, 3, ..., 1, 2, 3, ...]
      //              |     / |                    ^^^^^^^       ^^^^^^^
      //              | A / B |                    face A        face B
      //              | /     |
      //             (1)-----(2)
      //
      originalIndices[i0 + 0] = indices[k0 + 0];
      originalIndices[i0 + 1] = indices[k0 + 1];
      originalIndices[i0 + 2] = indices[k0 + 3];
      originalIndices[i0 + 3] = indices[k0 + 1];
      originalIndices[i0 + 4] = indices[k0 + 2];
      originalIndices[i0 + 5] = indices[k0 + 3];
    }
    originalFacesStartIndices[++f0] = originalFacesStartIndices[f0] + 3;
    originalFacesStartIndices[++f0] = originalFacesStartIndices[f0] + 3;
  }
  if (meshpartInfo.faceType != MeshFaceType::POLYGONAL) {
    originalInfo.faceType = hasQuad ?
      MeshFaceType::TRIANGULAR_QUADRILATERAL : MeshFaceType::TRIANGULAR;
  }
  std::swap(indices, originalIndices);
  std::swap(facesStartIndices, originalFacesStartIndices);
  std::swap(static_cast<GeometryMeshpartInfo&>(meshpartInfo), originalInfo);
  return Error::OK;
}

Error ConnectivityRegularizer::undoRegularization(
  const GeometryContext& geomCtx,
  CornerAttributeContext& cornerAttCtx) {
  if (!geomCtx.connectivityRegularized()) {
    return Error::OK;
  }
  const auto codedFaceCount = geomCtx.codedFaceCount();
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto& originalFacesStartIndices = geomCtx.originalFacesStartIndices();
  const auto& regularizedEdges = geomCtx.regularizedEdges();
  auto& indices = cornerAttCtx.attributeIndices();
  std::vector<int32_t> originalIndices(geomCtx.reconIndexCount());
  for (int32_t f0 = 0, f1 = 0; f1 < codedFaceCount; ++f1) {
    const auto i0 = originalFacesStartIndices[f0];
    const auto k0 = facesStartIndices[f1];
    const auto k1 = facesStartIndices[f1 + 1];
    if (regularizedEdges[f1] < 0) {
      std::copy(
        indices.begin() + k0,
        indices.begin() + k1,
        originalIndices.begin() + i0);
      ++f0;
      continue;
    }

    if (regularizedEdges[f1]) {
      // Add a diagonal edge between vertices 0 and 2 to separate
      // the quad face C into triangular faces A and B. For example:
      //
      // Before:     (0)-----(3)   indices = [..., 0, 1, 2, 3, ...]
      //              |       |                    ^^^^^^^^^^
      //              |   C   |                      face C
      //              |       |
      //             (1)-----(2)
      //
      // After:      (0)-----(3)   indices = [..., 0, 1, 2, ..., 0, 2, 3, ...]
      //              | \     |                    ^^^^^^^       ^^^^^^^
      //              | A \ B |                    face A        face B
      //              |     \ |
      //             (1)-----(2)
      //
      originalIndices[i0 + 0] = indices[k0 + 0];
      originalIndices[i0 + 1] = indices[k0 + 1];
      originalIndices[i0 + 2] = indices[k0 + 2];
      originalIndices[i0 + 3] = indices[k0 + 0];
      originalIndices[i0 + 4] = indices[k0 + 2];
      originalIndices[i0 + 5] = indices[k0 + 3];
    } else {
      // Add a diagonal edge between vertices 1 and 3 to separate
      // the quad face C into triangular faces A and B. For example:
      //
      // Before:     (0)-----(3)   indices = [..., 0, 1, 2, 3, ...]
      //              |       |                    ^^^^^^^^^^
      //              |   C   |                      face C
      //              |       |
      //             (1)-----(2)
      //
      // After:      (0)-----(3)   indices = [..., 0, 1, 3, ..., 1, 2, 3, ...]
      //              |     / |                    ^^^^^^^       ^^^^^^^
      //              | A / B |                    face A        face B
      //              | /     |
      //             (1)-----(2)
      //
      originalIndices[i0 + 0] = indices[k0 + 0];
      originalIndices[i0 + 1] = indices[k0 + 1];
      originalIndices[i0 + 2] = indices[k0 + 3];
      originalIndices[i0 + 3] = indices[k0 + 1];
      originalIndices[i0 + 4] = indices[k0 + 2];
      originalIndices[i0 + 5] = indices[k0 + 3];
    }
    f0 += 2;
  }
  std::swap(originalIndices, indices);
  cornerAttCtx.attributeMeshpartInfo().indexCount = geomCtx.reconIndexCount();
  return Error::OK;
}

Error
ConnectivityRegularizer::undoRegularization(
  const GeometryContext& geomCtx, FaceAttributeContext& faceAttCtx)
{
  if (!geomCtx.connectivityRegularized()) {
    return Error::OK;
  }
  const auto faceCount1 = geomCtx.codedFaceCount();
  const auto& regularizedEdges = geomCtx.regularizedEdges();
  auto& indices = faceAttCtx.attributeIndices();
  std::vector<int32_t> originalIndices(geomCtx.reconFaceCount());
  for (int32_t f0 = 0, f1 = 0; f1 < faceCount1; ++f1) {
    originalIndices[f0] = indices[f1];
    ++f0;
    if (regularizedEdges[f1] >= 0) {
      originalIndices[f0] = indices[f1];
      ++f0;
    }
  }
  std::swap(originalIndices, indices);
  faceAttCtx.attributeMeshpartInfo().indexCount = geomCtx.reconFaceCount();
  return Error::OK;
}

ConnectivityRegularizer::ConnectivityRegularizer(
  const ConnectivityRegularizationEncodingParameters& params,
  const CornerTable& ct,
  GeometryContext& ctx,
  std::queue<Quad>& quads) :
    _params(params),
    _ct(ct),
    _ctx(ctx),
    _quads(quads),
    _visitedFaces(ctx.reconFaceCount(), 0),
    _attSeamEdges(ctx.reconIndexCount(), false) {}

bool ConnectivityRegularizer::init(const GeometryMeshpart& geometryMeshpart) {
  computeEdgeNorms();
  if (!_ctx.connectivityRegularized()) {
    // Compute surface stats only, so no need to mark seam edges.
    return false;
  }
  for (const AttributeMeshpart* meshpart : geometryMeshpart.attMeshparts) {
    const auto attScope = meshpart->info.scope;
    if (meshpart->info.vectorCount == 0 ||
        attScope == AttributeScope::VERTEX ||
        meshpart->info.sparse) {
      continue;
    } else if (
      attScope == AttributeScope::CORNER && !meshpart->info.explicitIndices) {
      // All edges are seam edges when corner attribnute has implicit indices.
      return true;
    }
    markSeamEdges(*meshpart);
  }
  return false;
}

int32_t ConnectivityRegularizer::computeSurfaceSharpness() {
  const auto& positions = _ctx.positions();
  int64_t totalSharpness = 0;
  int32_t count = 0;
  std::vector<bool> visitedCorners(_ct.cornerCount(), false);
  for (int32_t cornerIndex = 0; cornerIndex < _ct.cornerCount();
       cornerIndex++) {
    const auto index = _ct.index(cornerIndex);
    if (visitedCorners[index]) {
      // Edge sharpness was already assigned while processing the opposite
      // corner.
      continue;
    }

    // Get corners and positions of two triangles adjacent to the current edge.
    //
    //       (3)-----(2)
    //       / \ g o /
    //      / p \ h /
    //     / a n \ /
    //   (0)-----(1)
    //
    const auto cornerA = cornerIndex;
    const auto cornerO = _ct.opposite(cornerA);
    if (cornerO == -1) {
      // Edge (p)-(n) is on the boundary and has no sharpnes defined.
      continue;
    }
    const auto cornerP = _ct.previous(cornerA);
    const auto cornerN = _ct.next(cornerA);
    const auto cornerG = _ct.previous(cornerO);
    const auto cornerH = _ct.next(cornerO);

    // Skip degenerate triangles.
    if (edgeNorm2(cornerA) == 0 || edgeNorm2(cornerP) == 0 ||
        edgeNorm2(cornerN) == 0 || edgeNorm2(cornerG) == 0 ||
        edgeNorm2(cornerH) == 0) {
      continue;
    }

    const auto& posA = positions[_ct.vertex(cornerA)];
    const auto& posP = positions[_ct.vertex(cornerP)];
    const auto& posN = positions[_ct.vertex(cornerN)];
    const auto& posO = positions[_ct.vertex(cornerO)];

    // Caluclate a few edge vectors.
    const GVec pa = posA - posP;
    const GVec pn = posN - posP;
    const GVec po = posO - posP;
    const GVec no = posO - posN;

    // Calculate dot product of the 013 triangle normal and (p)-(o) edge vector.
    const Vec3<int64_t> line = Vec3<int64_t>(po[0], po[1], po[2]);
    const Vec3<int64_t> normal = cross<int64_t>(pa, pn);
    const auto dotProduct = std::abs(dot<int64_t>(normal, line));
    const auto normNormal = norm2<int64_t>(normal);
    const auto normLine = edgeNorm2(cornerH);
    constexpr int64_t kLimit = 1LL << 31;  // Avoid signed integer overflow.
    const auto normProduct =
        (normNormal <= kLimit)
            ? approximateSqrt(normNormal * normLine)
            : approximateSqrt(normNormal) * approximateSqrt(normLine);

    // Calculate edge sharpness.
    const bool degen = normProduct == 0;
    if (!degen) {
      totalSharpness += 1024 * dotProduct / normProduct;
    }
    count++;

    // Mark corners opposite of this edge as visited.
    visitedCorners[index] = true;
    visitedCorners[_ct.index(cornerO)] = true;
  }
  return (count == 0) ? 1024 : (totalSharpness / count);
}

int32_t ConnectivityRegularizer::computeSurfaceRegularity() {
  // Count the number of actual quad faces.
  const auto& facesStartIndices = _ctx.originalFacesStartIndices().empty()
    ? _ctx.facesStartIndices()
    : _ctx.originalFacesStartIndices();
  int32_t quadCount = 0;
  for (int i = 1; i < facesStartIndices.size(); i++) {
    quadCount += facesStartIndices[i] - facesStartIndices[i - 1] == 4;
  }

  // Regularity is defined as percentage of detected quad faces plus the actual
  // quad faces in the overall number of faces.
  const auto quadDetectedPercent = 100 * 6 * _quadCount / _ct.cornerCount();
  const auto quadFacePercent = 100 * quadCount / _ctx.reconFaceCount();
  return std::min(100, quadDetectedPercent + quadFacePercent);
}

void ConnectivityRegularizer::computeEdgeNorms() {
  const auto& positions = _ctx.positions();

  // Pre-compute L2 norms for all mesh edges.
  _edgeNorms2.resize(_ct.cornerCount(), -1);
  for (int32_t cornerIndex = 0; cornerIndex < _ct.cornerCount();
       cornerIndex++) {
    const auto index = _ct.index(cornerIndex);
    if (_edgeNorms2[index] != -1) {
      // Edge norm was already assigned while processing the opposite corner.
      continue;
    }

    // Compute L2 norm of the edge corresponding to the current corner.
    const auto cornerP = _ct.previous(cornerIndex);
    const auto cornerN = _ct.next(cornerIndex);
    const auto& posP = positions[_ct.vertex(cornerP)];
    const auto& posN = positions[_ct.vertex(cornerN)];
    const auto norm2 = norm2Checked(posP - posN);

    // Assign the norm to the edge at this corner and at the opposite corner.
    _edgeNorms2[index] = norm2;
    const auto cornerOpp = _ct.opposite(cornerIndex);
    if (cornerOpp != -1) {
      const auto indexOpp = _ct.index(cornerOpp);
      _edgeNorms2[indexOpp] = norm2;
    }
  }
}

void ConnectivityRegularizer::markSeamEdges(
  const AttributeMeshpart& attributeMeshpart) {
  // TODO(vytyaz): Skip non-triangular faces.
  const auto attIndices = attributeMeshpart.buffers.indices;
  const auto attValues = attributeMeshpart.buffers.values;
  for (int32_t cornerIndex = 0; cornerIndex < _ct.cornerCount();
       cornerIndex++) {
    const auto index = _ct.index(cornerIndex);
    if (_attSeamEdges[index]) {
      // Edge is already marked as seam while processing the opposite corner.
      continue;
    }

    // Boundary edges are not considered seam edges.
    const auto cornerOpp = _ct.opposite(cornerIndex);
    if (cornerOpp == -1) {
      // This is a boundary edge.
      continue;
    }

    if (attributeMeshpart.info.scope == AttributeScope::FACE) {
      const auto faceIndex1 = _ct.faceIndex(cornerIndex);
      const auto faceIndex2 = _ct.faceIndex(cornerOpp);
      const auto faceAtt1 = attValues.vectorAtIndex<int32_t>(faceIndex1)[0];
      const auto faceAtt2 = attValues.vectorAtIndex<int32_t>(faceIndex2)[0];
      if (faceAtt1 == faceAtt2) {
        // This is not a seam edge.
        continue;
      }
    } else {
      // Determine whether the edge corresponding to the current corner is an
      // attribute seam, that is having different attribute value indices across
      // the edge.
      //
      //           a     c
      //   Edge:  o-------o
      //           b     d
      //
      const auto indexA = _ct.index(_ct.next(cornerIndex));
      const auto indexB = _ct.index(_ct.previous(cornerOpp));
      const auto indexC = _ct.index(_ct.previous(cornerIndex));
      const auto indexD = _ct.index(_ct.next(cornerOpp));
      const auto a = attIndices.vectorAtIndex<int32_t>(indexA)[0];
      const auto b = attIndices.vectorAtIndex<int32_t>(indexB)[0];
      const auto c = attIndices.vectorAtIndex<int32_t>(indexC)[0];
      const auto d = attIndices.vectorAtIndex<int32_t>(indexD)[0];
      if (a == b && c == d) {
        // This is not a seam edge.
        continue;
      }
    }

    // Mark the seam edge at this corner and at the opposite corner.
    _attSeamEdges[index] = true;
    _attSeamEdges[_ct.index(cornerOpp)] = true;
  }
}

bool ConnectivityRegularizer::isRightTriangle(
  const int32_t legsSq, const int32_t hypoSq) {
  const uint64_t m = 100 + _params.rectangleChoicePercent;
  return 100l * hypoSq < m * legsSq && 100l * legsSq < m * hypoSq;
}

bool ConnectivityRegularizer::isParallelogram(const Quad &quad) {
  // The quad must have non-zero-length edges.
  if (edgeNorm2(_ct.previous(quad.a)) == 0 ||
      edgeNorm2(_ct.next(quad.a)) == 0 ||
      edgeNorm2(_ct.previous(quad.b)) == 0 ||
      edgeNorm2(_ct.next(quad.b)) == 0){
    return false;
  }

  // Check how well the parallelogram prediction works for a quad:
  //
  //       (3)------(2)
  //       / \    b /
  //      /   \    /
  //     / a   \  /
  //    (0)-----(1)
  //
  const auto vertex0 = _ct.vertex(quad.a);
  const auto vertex1 = _ct.vertex(_ct.next(quad.a));
  const auto vertex2 = _ct.vertex(quad.b);
  const auto vertex3 = _ct.vertex(_ct.next(quad.b));
  if (vertex1 == vertex3) {
    // Two triangles have incompatible orientation,
    // so they cannot form a parallelogram.
    return false;
  }

  // Get vertex positions.
  const auto& positions = _ctx.positions();
  const auto& pos0 = positions[vertex0];
  const auto& pos1 = positions[vertex1];
  const auto& pos2 = positions[vertex2];
  const auto& pos3 = positions[vertex3];

  // Make parallelogram prediction and compute correction.
  const auto pred2 = pos1 + pos3 - pos0;
  const auto corr2 = pos2 - pred2;

  // Compute L2 norm of the shorter diagonal.
  const auto minDiagNorm2 = std::min(
    norm2Checked(pos2 - pos0), edgeNorm2(quad.a));

  // The quad is considered a parallelogram if its correction vector is at most
  // a predetermined fraction of the shorter quad diagonal.
  return norm2Checked(corr2) <= minDiagNorm2 / _params.parallelogramChoiceScale;
}

bool ConnectivityRegularizer::isRectangle(const Quad &quad) {
  const auto hypoSq = edgeNorm2(quad.a);
  auto legsSq =
    edgeNorm2(_ct.next(quad.a)) + edgeNorm2(_ct.previous(quad.a));

  // Check whether this triangle is a right triangle.
  if (!isRightTriangle(legsSq, hypoSq)) {
    return false;
  }

  legsSq =
    edgeNorm2(_ct.next(quad.b)) + edgeNorm2(_ct.previous(quad.b));

  // Check whether the opposite triangle is a right triangle.
  if (!isRightTriangle(legsSq, hypoSq)) {
    return false;
  }
  return true;
}

bool ConnectivityRegularizer::isRectangle(
  const int32_t cornerIndex, Quad &quad) {
  if (!isUnvisitedTriangle(cornerIndex)) {
    return false;
  }

  // Get triangle vertex positions.
  const auto corner0 = cornerIndex;
  const auto corner1 = _ct.next(cornerIndex);
  const auto corner2 = _ct.previous(cornerIndex);

  // Get squared lengths of triangle edge positions.
  //
  //        o
  //       / \
  //    C / 2 \ B
  //     / 0 1 \
  //    o-------o
  //        A
  const auto edgeASq = edgeNorm2(corner2);
  const auto edgeBSq = edgeNorm2(corner0);
  const auto edgeCSq = edgeNorm2(corner1);

  // Find hypotenuse squared and the sum of the legs squared.
  const auto hypoSq = std::max(edgeASq, std::max(edgeBSq, edgeCSq));
  int32_t legsSq;
  if (hypoSq == edgeASq) {
    legsSq = edgeBSq + edgeCSq;
    quad.a = corner2;
  } else if (hypoSq == edgeBSq) {
    legsSq = edgeASq + edgeCSq;
    quad.a = corner0;
  } else {
    legsSq = edgeASq + edgeBSq;
    quad.a = corner1;
  }

  quad.b = _ct.opposite(quad.a);
  if (!isUnvisitedTriangle(quad.b)) {
    return false;
  }

  // Check whether this triangle is a right triangle.
  if (!isRightTriangle(legsSq, hypoSq)) {
    return false;
  }

  // Get squared lengths of the opposite triangle legs positions.
  const auto oppLeg1Sq = edgeNorm2(_ct.previous(quad.b));
  const auto oppLeg2Sq = edgeNorm2(_ct.next(quad.b));
  const auto oppLegsSq = oppLeg1Sq + oppLeg2Sq;

  // Check whether the opposite triangle is a right triangle.
  if (!isRightTriangle(oppLegsSq, hypoSq)) {
    return false;
  }
  return isParallelogram(quad);
}

bool ConnectivityRegularizer::chooseNeighborQuad(
  const int32_t cornerG,
  const Vec3<int32_t> &posW,
  const Vec3<int32_t> &posX,
  const Vec3<int32_t> &posY,
  const Vec3<int32_t> &posZ,
  Quad &neighbor) {
  const auto& positions = _ctx.positions();

  // There are two candidate quads (w)-(x)-(1)-(0) and (w)-(x)-(2)-(1).
  //
  //      (0)-----(1)-----(2)          (0)-----(1)-----(2)
  //        \ a   / \   c /              \ a   / \   c /
  //         \   / b \   /                \   / b \   /
  //          \ / l r \ /                  \ / l r \ /
  //          (w)-----(x)        or        (w)-----(x)
  //           |     / |                    | \     |
  //           | g /   |                    |   \ g |
  //           | /     |                    |     \ |
  //          (y)-----(z)                  (y)-----(z)
  //
  const auto cornerB = _ct.opposite(cornerG);
  if (!isUnvisitedTriangle(cornerB)) {
    return false;
  }
  const auto cornerL = _ct.next(cornerB);
  const auto cornerR = _ct.previous(cornerB);
  const auto cornerA = _ct.opposite(cornerR);
  const auto cornerC = _ct.opposite(cornerL);

  // Check if triangles (w)-(1)-(0) and (x)-(2)-(1) are available.
  const bool noA = !isUnvisitedTriangle(cornerA);
  const bool noC = !isUnvisitedTriangle(cornerC);
  if (noA && noC) {
    return false;
  }

  const auto gateNorm2 = edgeNorm2(cornerG);
  const auto deltaThreshold = gateNorm2 / _params.neighborQuadChoiceScale;
  int32_t deltaA = deltaThreshold;
  int32_t deltaC = deltaThreshold;

  // Compute positions where neighbor quad vertices are ideally expected to be
  // by extrapolating the verticel quad edges.
  const auto predL = 2 * posW - posY;
  const auto predR = 2 * posX - posZ;

  // Comute how far the neighbor quad vertices are from expected positions.
  const auto& pos1 = positions[_ct.vertex(cornerB)];
  const auto delta1L = norm2Checked(pos1 - predL);
  const auto delta1R = norm2Checked(pos1 - predR);
  if (!noA) {
    const auto& pos0 = positions[_ct.vertex(cornerA)];
    const auto delta0L = norm2Checked(pos0 - predL);
    deltaA = delta0L + delta1R;
  }
  if (!noC) {
    const auto& pos2 = positions[_ct.vertex(cornerC)];
    const auto delta2R = norm2Checked(pos2 - predR);
    deltaC = delta2R + delta1L;
  }

  // Check if neighbor (w)-(x)-(1)-(0) positions are close enough to the
  // expected positions and are also better than those of the other neighbor.
  if (!noA && deltaA <= deltaThreshold && (deltaA < deltaC || noC)) {
    neighbor.a = cornerR;
    neighbor.b = cornerA;
    return isParallelogram(neighbor);
  }

  // Check if neighbor (w)-(x)-(2)-(1) positions are close enough to the
  // expected positions and are also better than those of the other neighbor.
  if (!noC && deltaC <= deltaThreshold && (deltaC < deltaA || noA)) {
    neighbor.a = cornerL;
    neighbor.b = cornerC;
    return isParallelogram(neighbor);
  }
  return false;
}

void ConnectivityRegularizer::processQuad(const Quad &quad) {
  assert(quad.a != -1);
  assert(quad.b != -1);
  if (isFaceVisited(quad.a) || isFaceVisited(quad.b)) {
    return;
  }
  markFaceVisited(quad.a);
  markFaceVisited(quad.b);
  ++_quadCount;

  if (_attSeamEdges[_ct.index(quad.a)]) {
    ++_seamQuadCount;
  } else {
    removeEdge(quad.a, quad.b);
    _rectCount += isRectangle(quad);
  }

  // Queue the four neighbor quads.
  //
  //            o-------o
  //            | \     |
  //            |   \   |
  //            | u   \ |
  //    o------(0)-----(3)------o
  //    | \   l | a   / | r   / |
  //    |   \   |   /   |   /   |
  //    |     \ | /   b | /     |
  //    o------(1)-----(2)------o
  //            | d   / |
  //            |   /   |
  //            | /     |
  //            o-------o
  //
  const auto& positions = _ctx.positions();
  const auto& pos0 = positions[_ct.vertex(quad.a)];
  const auto& pos1 = positions[_ct.vertex(_ct.next(quad.a))];
  const auto& pos2 = positions[_ct.vertex(quad.b)];
  const auto& pos3 = positions[_ct.vertex(_ct.next(quad.b))];

  const auto gateU = _ct.next(quad.a);
  const auto gateL = _ct.previous(quad.a);
  const auto gateD = _ct.next(quad.b);
  const auto gateR = _ct.previous(quad.b);

  // Define lambda functions for processing the four neighbor quads.
  auto processU = [&]() {
    Quad quadU;
    if (chooseNeighborQuad(gateU, pos0, pos3, pos1, pos2, quadU)) {
      _quads.push(quadU);
    }
  };
  auto processL = [&]() {
    Quad quadL;
    if (chooseNeighborQuad(gateL, pos1, pos0, pos2, pos3, quadL)) {
      _quads.push(quadL);
    }
  };
  auto processD = [&]() {
    Quad quadD;
    if (chooseNeighborQuad(gateD, pos2, pos1, pos3, pos0, quadD)) {
      _quads.push(quadD);
    }
  };
  auto processR = [&]() {
    Quad quadR;
    if (chooseNeighborQuad(gateR, pos3, pos2, pos0, pos1, quadR)) {
      _quads.push(quadR);
    }
  };

  // First process neighbors in the direction of longer quad edges.
  const auto u = edgeNorm2(gateU);
  const auto l = edgeNorm2(gateL);
  const auto d = edgeNorm2(gateD);
  const auto r = edgeNorm2(gateR);
  if (l + r > u + d) {
    processU();
    processD();
    processL();
    processR();
  } else {
    processL();
    processR();
    processU();
    processD();
  }
}

void ConnectivityRegularizer::removeEdge(int32_t cornerA, int32_t cornerB) {
  auto& facesStartIndices = _ctx.facesStartIndices();
  auto& irregularEdges = _ctx.irregularEdges();
  auto& triangleToQuad = _ctx.triangleToQuad();
  auto& indices = _ctx.indices();
  if (triangleToQuad.empty()) {
    // We are collecting mesh surface statistics only.
    return;
  }

  // Rearrange vertex indices for triangular faces A and B, such that the
  // diagonal edge is removed resulting in quad face C. For example:
  //
  // Before:    (0)-----(3)   indices = [..., 3, 0, 1, ..., 3, 1, 2, ...]
  //             | a   / |                    ^^^^^^^       ^^^^^^^
  //             | A / B |                    face A        face B
  //             | /   b |
  //            (1)-----(2)
  //
  // After:     (0)-----(3)   indices = [..., 0, 1, 2, 3, ...]
  //             |       |                    ^^^^^^^^^^
  //             |   C   |                      face C
  //             |       |
  //            (1)-----(2)
  //

  // Get quad vertex indices.
  const auto vertex0 = _ct.vertex(cornerA);
  const auto vertex1 = _ct.vertex(_ct.next(cornerA));
  const auto vertex2 = _ct.vertex(cornerB);
  const auto vertex3 = _ct.vertex(_ct.next(cornerB));

  const auto quadCount = irregularEdges.size();
  const auto faceA = _ct.faceIndex(cornerA);
  const auto faceB = _ct.faceIndex(cornerB);
  triangleToQuad[faceA] = quadCount;
  triangleToQuad[faceB] = quadCount;

  const auto i0 = 4 * quadCount;
  indices[i0 + 0] = vertex0;
  indices[i0 + 1] = vertex1;
  indices[i0 + 2] = vertex2;
  indices[i0 + 3] = vertex3;

  facesStartIndices[quadCount + 1] = facesStartIndices[quadCount] + 4;

  irregularEdges.push_back(
    {_ct.faceIndex(cornerA), _ct.index(cornerA),
     _ct.faceIndex(cornerB), _ct.index(cornerB)});
}

bool ConnectivityRegularizer::isFaceVisited(const int32_t cornerIndex) const {
  return _visitedFaces[_ct.faceIndex(cornerIndex)];
}

void ConnectivityRegularizer::markFaceVisited(const int32_t cornerIndex) {
  _visitedFaces[_ct.faceIndex(cornerIndex)] = true;
}

int32_t ConnectivityRegularizer::norm2Checked(const GVec& vec) const {
  // To avoid a signed integer overflow while computing a sum of L2 norms of two
  // three-dimensional vectors, we check that each vector component is small
  // enough. Otherwise, a clamped value is returned, so that a sum of two such
  // values will not overflow. Ideally this would be sqrt((2^31 - 1) / 3 / 2)
  // but (2^31 - 1) >> 17 is close enough on the safe side.
  constexpr int32_t kMaxAbsValue = std::numeric_limits<int32_t>::max() >> 17;
  for (int i = 0; i < 3; i++) {
    if (std::abs(vec[i]) > kMaxAbsValue) {
      // A sum of two such values will not overflow.
      const GVec maxVec(kMaxAbsValue, kMaxAbsValue, kMaxAbsValue);
      return norm2<int32_t>(maxVec);
    }
  }
  return norm2<int32_t>(vec);
}

}  // namespace pmc
