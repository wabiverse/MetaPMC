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

#include <queue>

#include <lib/private/attribute/pmCornerAttributeContext.hpp>
#include <lib/private/attribute/pmFaceAttributeContext.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmCornerTable.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

namespace pmc {

// Regularizes triangular mesh connectivity and restores the regularized
// connectivity back to the original. The regularization works with triangular
// meshes obtained by triangulation of regular quad grids. The regularization
// removes quad diagonal edges introduced by triangulation, such that
// the original quads are recovered, for example:
//
//    Original connectivity:                   Regularized connectivity:
//
//    o-----o-----o-----o-----o                o-----o-----o-----o-----o
//    |   / |   / |   / | \   |                |     |     |     |     |
//    | /   | /   | /   |   \ |                |     |     |     |     |
//    o-----o-----o-----o-----o                o-----o-----o-----o-----o
//    |   / | \   |   / |   / |       >>       |     |     |     |     |
//    | /   |   \ | /   | /   |                |     |     |     |     |
//    o-----o-----o-----o-----o                o-----o-----o-----o-----o
//    |   / |   / | \   |   / |                |     |     |     |     |
//    | /   | /   |   \ | /   |       <<       |     |     |     |     |
//    o-----o-----o-----o-----o                o-----o-----o-----o-----o
//    | \   | \   |   / |   / |                |     |     |     |     |
//    |   \ |   \ | /   | /   |                |     |     |     |     |
//    o-----o-----o-----o-----o                o-----o-----o-----o-----o
//
class ConnectivityRegularizer {
public:
  // Describes statistics of geometry surface.
  struct SurfaceStats {
    // Regularity of surface sampling.
    int32_t regularity = -1;

    // Sharpness of the surface (opposite of smoothness).
    int32_t sharpness = -1;
  };

  // Regularizes connectivity of geometry. If `stats` is not a nullptr, then
  // geometry surface statistics will be collected, even when the actual
  // regularization is skipped (when `ctx.regularizedEdges()` is empty).
  static Error doRegularization(
    const ConnectivityRegularizationEncodingParameters& params,
    const GeometryMeshpart& geometryMeshpart,
    GeometryContext& ctx,
    SurfaceStats* stats);

  // Regularize connectivity of a corner attribute consistent with geometry.
  static Error doRegularization(
    const GeometryContext &geomCtx,
    CornerAttributeContext& cornerAttCtx);

  // Rearrange face attribute values consistent with geometry.
  static Error doRegularization(
    const GeometryContext &geomCtx,
    const int32_t dim,
    const ArrayBuffer& attValues,
    std::vector<int32_t>& attributes);

  // Restores the original connectivity of geometry.
  static Error undoRegularization(GeometryContext& ctx);

  // Restores the original connectivity of a corner attribute.
  static Error undoRegularization(
    const GeometryContext& geomCtx,
    CornerAttributeContext& cornerAttCtx);

  // Restores the original connectivity of a face attribute.
  static Error undoRegularization(
    const GeometryContext& geomCtx, FaceAttributeContext& faceAttCtx);

private:

  // Describes a pair of triangles comprising a quad.
  //
  //    o-------o
  //    | a   / |
  //    |   /   |
  //    | /   b |
  //    o-------o
  //
  struct Quad {
    // Corner indices opposite of the diagonal edge.
    int32_t a = -1;
    int32_t b = -1;
  };

  ConnectivityRegularizer(
    const ConnectivityRegularizationEncodingParameters& params,
    const CornerTable& ct,
    GeometryContext& ctx,
    std::queue<Quad>& quads);

  // Initializes the connectivity regularizer.
  // Returns true if all edges are seam edges.
  bool init(const GeometryMeshpart& geometryMeshpart);

  // Computes regularity of geometry surface.
  int32_t computeSurfaceRegularity();

  // Computes sharpness of geometry surface.
  int32_t computeSurfaceSharpness();

  // Pre-computes L2 norms of all edges.
  void computeEdgeNorms();

  // Detects and marks attribute seam edges.
  void markSeamEdges(const AttributeMeshpart& attributeMeshpart);

  // Checks whether a triangle described by its assumed legs and hypotenuse
  // squared is close to be a right triangle.
  bool isRightTriangle(const int32_t legsSq, const int32_t hypoSq);

  // Checks whether a quad is close to be a parallelogram.
  bool isParallelogram(const Quad &quad);

  bool isRectangle(const Quad &quad);

  // Checks whether a given corner is in a quad that is close to be a rectangle.
  // If detected, populates the `quad` struct with rectangle corners.
  bool isRectangle(const int32_t cornerIndex, Quad &quad);

  // Given four positions of a quad and a corner opposite of quad edge,
  // considers two candidate neighbor quads across the edge and chooses a quad
  // that is more likely to be an original quad before triangulation. This is
  // done by predicting quad vertex positions via edge extrapolation and
  // comparing those positions to vertex positions in two candidate quads.
  bool chooseNeighborQuad(
    const int32_t cornerG,
    const Vec3<int32_t>& posW,
    const Vec3<int32_t>& posX,
    const Vec3<int32_t>& posY,
    const Vec3<int32_t>& posZ,
    Quad &neighbor);

  // Remove the diagonal of a given quad. Finds four neighbor quads
  // and determines whether their diagonals need to be removed.
  // The neighbors are added to the queue to be processed later.
  void processQuad(const Quad &quad);

  void removeEdge(int32_t cornerA, int32_t cornerB);

  bool isFaceVisited(const int32_t cornerIndex) const;
  void markFaceVisited(const int32_t cornerIndex);

  // Returns L2 norm of `vec` or a smaller value to avoid signed integer
  // overflow during L2 norm computation or during a following addition.
  int32_t norm2Checked(const GVec& vec) const;

  // Clears context data associated with connectivity regularization and
  // sets connectivity regularization flags to false.
  static void disableRegularization(GeometryContext& ctx);

  // Updates connectivity based on detected original quads.
  static void updateConnectivity(GeometryContext& ctx);

  // Returns pre-computed L2 norm of an egde opposite to a given corner.
  inline int32_t edgeNorm2(const int32_t cornerIndex) const {
    return _edgeNorms2[_ct.index(cornerIndex)];
  }

  // Returns true is face with a given corner is a unvisited triangle.
  inline bool isUnvisitedTriangle(const int32_t cornerIndex) const {
    return cornerIndex != -1 &&
           !isFaceVisited(cornerIndex) &&
           _ct.faceDegree(cornerIndex) == 3;
  }

private:
  const ConnectivityRegularizationEncodingParameters& _params;
  const CornerTable& _ct;
  SurfaceStats* _stats;
  GeometryContext& _ctx;
  std::queue<Quad>& _quads;
  std::vector<bool> _visitedFaces;
  std::vector<bool> _attSeamEdges;
  std::vector<int32_t> _edgeNorms2;
  int32_t _quadCount = 0;
  int32_t _rectCount = 0;
  int32_t _seamQuadCount = 0;
};

}  // namespace pmc
