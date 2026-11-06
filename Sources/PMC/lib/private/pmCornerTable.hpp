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

namespace pmc {

// Triangulates a polygonal mesh and creates a corner table. The corner table
// provides methods for navigation of mesh connectivity via triangle corners,
// such as next, previous, opposite, etc. Information about the original
// polygonal mesh is maintained by mapping each corner to the original polygonal
// face vertex count, and to a flag identifying the original face edges vs
// virtual edges introduced by triangulation.
class CornerTable {
public:
  CornerTable() = default;
  CornerTable(const CornerTable&) = delete;
  CornerTable& operator=(const CornerTable&) = delete;
  ~CornerTable() = default;

  // Creates a corner table of a polygonal mesh by triangulating its faces.
  // The `indices` contains face vertex indices in the current attribute. 
  // The `facesStartIndices` contain indices into the `indices` array 
  // for the starting vertices of each face. For example, 
  // `indices[facesStartIndices[3]]` is vertex index of the fourth face, 
  // and `indices[facesStartIndices[4]] - indices[facesStartIndices[3]]`
  // is the number of vertices in the fourth face. The `faceOrder` describes
  // the order of faces in which mesh faces will be processed while creating the
  // corners of the corner table. For example, `facesStartIndices[faceOrder[0]]`
  // refers to the starting vertex of the first processed face. The `faceOrder`
  // can be a nullptr, indicating that the faces are to be processed in the
  // natural order.
  Error init(
    const std::vector<int32_t>& indices,
    const std::vector<int32_t>& facesStartIndices,
    const std::vector<int32_t>* faceOrder,
    const int32_t vertexCount);

  // Returns the number of triangle corners.
  int32_t cornerCount() const { return _cornerCount; }

  // Returns the number of triangles.
  int32_t triangleCount() const { return _cornerCount / 3; }

  // Returns the number of original polygonal faces before
  // triangulation
  int32_t originalFaceCount() const { return int32_t(_firstFaceCornerIndex.size()) - 1; }

  // Returns triangle index of a triangle containing a corner `cornerIndex`.
  int32_t triangle(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    return cornerIndex / 3;
  }

  // Returns face index for a given `cornerIndex` of a triangle in that face.
  int32_t faceIndex(const int32_t cornerIndex) const {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    return _cornerToFace[cornerIndex];
  }

  // Returns the number of vertices in the original polygonal face before
  // triangulation given the `cornerIndex` of a triangle in that face.
  int32_t faceDegree(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    const auto faceIndex = _cornerToFace[cornerIndex];
    assert(faceIndex >= 0 && faceIndex < originalFaceCount());
    const int32_t cornersCount =
      _firstFaceCornerIndex[faceIndex + 1] - _firstFaceCornerIndex[faceIndex];
    return (cornersCount / 3) + 2;
  }

  // Given a triangle corner `cornerIndex`, returns the index of the next
  // corner within the same triangle (in the counter-clockwise direction).
  int32_t next(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    const int32_t shift[3] = {1, 1, -2};
    const auto nextCornerIndex = cornerIndex + shift[cornerIndex % 3];
    assert(nextCornerIndex >= 0 && nextCornerIndex < cornerCount());
    return nextCornerIndex;
  }

  // Given a triangle corner `cornerIndex`, returns the index of the previous
  // corner within the same triangle (in the clockwise direction).
  int32_t previous(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    const int32_t shift[3] = {2, -1, -1};
    const auto prevCornerIndex = cornerIndex + shift[cornerIndex % 3];
    assert(prevCornerIndex >= 0 && prevCornerIndex < cornerCount());
    return prevCornerIndex;
  }

  // Returns face vertex index in the current attribute
  // for a triangle corner `cornerIndex`.
  int32_t vertex(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    return _corners[cornerIndex];
  }

  // Returns index into the array of face vertex indices 
  // in the current attribute for a triangle corner `cornerIndex`.
  int32_t index(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    return _cornerToIndex[cornerIndex];
  }

  // Given a triangle corner `cornerIndex`, returns the index of the opposite
  // triangle corner, or -1 if the opposite edge is on a mesh boundary.
  int32_t opposite(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    return _oppositeCorners[cornerIndex];
  }

  // Indicates whether left or right edge of a triangle corner `cornerIndex` is
  // on a mesh boundary.
  bool onBoundary(const int32_t cornerIndex) const
  {
    return swingLeft(cornerIndex) == -1 || swingRight(cornerIndex) == -1;
  }

  // Indicates whether the opposite edge of a triangle corner `cornerIndex` is
  // on a mesh boundary (has no opposite corner).
  bool facesBoundary(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    return _oppositeCorners[cornerIndex] == -1;
  }

  // Given corner A at `cornerIndex`, returns corner B.
  //
  //    o-------o
  //     \     / \
  //      \ A /   \
  //       \ /   B \
  //        o-------o
  //
  int32_t right(const int32_t cornerIndex) const
  {
    return opposite(previous(cornerIndex));
  }

  // Given corner A at `cornerIndex`, returns corner B.
  //
  //        o-------o
  //       / \     /
  //      /   \ A /
  //     / B   \ /
  //    o-------o
  //
  int32_t left(const int32_t cornerIndex) const
  {
    return opposite(next(cornerIndex));
  }

  // Given corner A at `cornerIndex`, returns corner B.
  //
  //    o-------o
  //     \     / \
  //      \ A /   \
  //       \ / B   \
  //        o-------o
  //
  int32_t swingRight(const int32_t cornerIndex) const
  {
    const auto r = right(cornerIndex);
    return r < 0 ? -1 : previous(r);
  }

  // Given corner A at `cornerIndex`, returns corner B.
  //
  //        o-------o
  //       / \     /
  //      /   \ A /
  //     /   B \ /
  //    o-------o
  //
  int32_t swingLeft(const int32_t cornerIndex) const
  {
    const auto l = left(cornerIndex);
    return l < 0 ? -1 : next(l);
  }

  // Indicates whether the edge opposite of triangle corner `cornerIndex` is
  // the original polygonal face edge (false) or a virtual edge introduced by
  // triangulation (true).
  bool edgeTag(const int32_t cornerIndex) const
  {
    assert(cornerIndex >= 0 && cornerIndex < int32_t(_edgeTags.size()));
    return _edgeTags[cornerIndex];
  }

  // Returns adjacency of face vertices in the current attribute to triangle corners.
  const std::vector<int32_t>& adjacentCorners() const
  {
    return _vertexToCorner.neighbors();
  }

  // Returns the index of the first triangle corner adjacent to 
  // a given face vertex at index `vertexIndex` in the current attribute.
  int32_t adjacentCornersStartIndex(const int32_t vertexIndex) const
  {
    return _vertexToCorner.neighborsStartIndex(vertexIndex);
  }

  // Returns the index just after the last triangle corner adjacent to 
  // a given face vertex at index `vertexIndex` in the current attribute.
  int32_t adjacentCornersEndIndex(const int32_t vertexIndex) const
  {
    return _vertexToCorner.neighborsEndIndex(vertexIndex);
  }

  // Returns the number of triangle corners adjacent to 
  // a given face vertex at index `vertexIndex` in the current attribute.
  int32_t adjacentCornerCount(const int32_t vertexIndex) const
  {
    return _vertexToCorner.neighborCount(vertexIndex);
  }

  Error removeNonmanifoldEdges()
  {
    if (auto err = breakNonManifoldEdges(); err != Error::OK)
      return err;
    return computeVertexCorners(_vertexCount);
  }

  auto &nonManifoldVertexParents() const { return _nonManifoldVertexParents; }

  // Returns the local vertex index of a parent face at `cornerIndex`.
  // That is, the returned index will be in range [0, faceDegree - 1].
  int32_t localFaceVertexIndex(int32_t cornerIndex) const;

  int32_t firstFaceCornerIndex(int32_t faceIndex) const {
    assert(faceIndex >= 0 && faceIndex < _firstFaceCornerIndex.size());
    return _firstFaceCornerIndex[faceIndex];
  }

private:
  Error initCorners(
    const std::vector<int32_t>& indices,
    const std::vector<int32_t>& facesStartIndices,
    const std::vector<int32_t>* faceOrder);

  Error computeVertexToCorner();

  Error computeOppositeCorners(
    const std::vector<int32_t>& indices,
    const std::vector<int32_t>& facesStartIndices);

  Error computeEdgeTags();

  Error breakNonManifoldEdges();

  Error computeVertexCorners(int num_vertices);

  // Given a triangle corner `cornerIndex`, sets the index of the opposite
  // triangle corner.
  void setOpposite(const int32_t cornerIndex, const int32_t val)
  {
    assert(cornerIndex >= 0 && cornerIndex < cornerCount());
    _oppositeCorners[cornerIndex] = val;
  }

private:
  // The number of vertices in the current attribute (i.e. vectorCount).
  int32_t _vertexCount {0};

  // The number of triangle corners.
  int32_t _cornerCount {0};

  // Map from triangle corner to the original polygonal face
  // before triangulation.
  std::vector<int32_t> _cornerToFace;

  // First corner index for each polygonal face. All triangles
  // belonging to a single face are stored consecutively.
  std::vector<int32_t> _firstFaceCornerIndex;
  
  // Map from triangle corner to index into array of
  // face vertex indices in the current attribute.
  std::vector<int32_t> _cornerToIndex;

  // Map from triangle corner to face vertex index 
  // in the current attribute (i.e. attribute index or vector index).
  std::vector<int32_t> _corners;

  // Map from triangle corner to the opposite triangle corner.
  std::vector<int32_t> _oppositeCorners;

  // Map from triangle corner to a flag indicating whether an opposite edge
  // is the original polygonal face edge (false) or a virtual edge introduced
  // by triangulation (true).
  std::vector<bool> _edgeTags;

  // Map from face vertex index in the current attribute (i.e. attribute index or vector index) 
  // to a list of adjacent triangle corners.
  Adjacency<int32_t> _vertexToCorner;

  // Maps duplicated vertex index to original vertex index
  std::vector<int32_t> _nonManifoldVertexParents;
};

}  // namespace pmc
