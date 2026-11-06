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

#include <lib/private/pmCornerTable.hpp>

#include <algorithm>

namespace pmc {

Error
CornerTable::initCorners(
  const std::vector<int32_t>& indices,
  const std::vector<int32_t>& facesStartIndices,
  const std::vector<int32_t>* faceOrder)
{
  // Compute the number of triangles by triangulating all polygonal faces.
  auto triangleCount = 0;
  const auto faceCount = facesStartIndices.size() - 1;
  for (int32_t f = 0; f < faceCount; ++f) {
    const auto findex = faceOrder ? (*faceOrder)[f] : f;

    // For example, a triangulated quad consists of two triangles.
    const auto faceTriangleCount =
      facesStartIndices[findex + 1] - facesStartIndices[findex] - 2;
    assert(faceTriangleCount >= 1);
    triangleCount += faceTriangleCount;
  }

  // Compute the number of triangle corners.
  _cornerCount = 3 * triangleCount;

  // Allocate corner properties.
  _corners.resize(_cornerCount);
  _cornerToIndex.resize(_cornerCount);
  _cornerToFace.resize(_cornerCount);
  _firstFaceCornerIndex.resize(faceCount + 1);

  // Allocate and initialize a vector of opposite triangle corner indices.
  _oppositeCorners.assign(_cornerCount, -1);

  // Visit all faces.
  auto iter0 = _cornerToFace.begin();
  int32_t cindex = 0;
  for (int32_t f = 0; f < faceCount; ++f) {
    // Compute face degree (the number of face corners).
    const auto findex = faceOrder ? (*faceOrder)[f] : f;
    const auto i0 = facesStartIndices[findex];
    const auto i1 = facesStartIndices[findex + 1];
    const auto v0 = indices[i0];
    assert(v0 >= 0 && v0 < _vertexCount);
    const auto faceDegree = i1 - i0;
    _firstFaceCornerIndex[f] = cindex;

    // Assign face degree to all triangle corners of the current face.
    auto iter1 = iter0 + 3 * (faceDegree - 2);
    std::fill(iter0, iter1, f);
    iter0 = iter1;

    // Triangulate the current face as a fan around its first vertex.
    for (int32_t i = i0 + 1; i + 1 < i1; ++i) {
      const auto v1 = indices[i];
      const auto v2 = indices[i + 1];
      assert(v1 >= 0 && v1 < _vertexCount);
      assert(v2 >= 0 && v2 < _vertexCount);
      assert(cindex >= 0 & (cindex + 2) < _cornerCount);

      // Assign vertex indices to triangle corners.
      _corners[cindex] = v0;
      _corners[cindex + 1] = v1;
      _corners[cindex + 2] = v2;

      // Assign indices to triangle corners.
      _cornerToIndex[cindex] = i0;
      _cornerToIndex[cindex + 1] = i;
      _cornerToIndex[cindex + 2] = i + 1;

      if (i > i0 + 1) {
        // Not first triangle in the face.
        _oppositeCorners[cindex + 2] = cindex - 2;
        _oppositeCorners[cindex - 2] = cindex + 2;
      }

      cindex += 3;
    }
  }
  _firstFaceCornerIndex.back() = cindex;
  return Error::OK;
}

Error
CornerTable::computeVertexToCorner()
{
  // Compute a map from face vertex indices to adjacent triangle corners.
  _vertexToCorner.init(_vertexCount);
  for (int32_t cindex = 0; cindex < _cornerCount; ++cindex) {
    _vertexToCorner.incrementNeighborCount(_corners[cindex]);
  }
  _vertexToCorner.updateShift();
  for (int32_t cindex = 0; cindex < _cornerCount; ++cindex) {
    _vertexToCorner.addNeighbor(_corners[cindex], cindex);
  }
  return Error::OK;
}

Error
CornerTable::computeEdgeTags()
{
  _edgeTags.resize(_cornerCount);
  for (int32_t cindex = 0; cindex < _cornerCount; ++cindex) {
    const auto oindex = _oppositeCorners[cindex];
    assert(oindex >= -1 && oindex < _cornerCount);
    // tag the edge as virtual iff :
    // (1) opposite corner is defined, and
    // (2) both current and opposite corners belong the same face.
    const auto isVirtualEdge =
        oindex >= 0 && _cornerToFace[cindex] == _cornerToFace[oindex];
    _edgeTags[cindex] = isVirtualEdge;
  }
  return Error::OK;
}

Error
CornerTable::computeOppositeCorners(
  const std::vector<int32_t>& indices,
  const std::vector<int32_t>& facesStartIndices)
{
  // The idea is for each vertex (v) to find pairs of adjacent triangles sharing
  // an edge and that vertex, and then to mark two corners (a and b) across that
  // edge as the opposite corners, as shown here:
  //
  //    o-------o
  //     \ b   / \
  //      \   /   \
  //       \ /   a \
  //       (v)------o
  //

  // repeatedVertex[v] = 1 means vertex v is a repeated vertex
  // in a degenerate face, so we skip computing opposite corners
  // with respect to an edge with an ending vertex v.
  std::vector<int8_t> repeatedVertex(_vertexCount, 0);
  const auto it0 = indices.begin();
  const auto faceCount = facesStartIndices.size() - 1;
  for (int32_t findex = 0; findex < faceCount; ++findex) {
    const auto start = facesStartIndices[findex];
    const auto end = facesStartIndices[findex + 1];
    const auto last = end - 1;
    for (int32_t i = start; i < last; ++i) {
      const auto v = indices[i];
      if (repeatedVertex[v]) {
        continue;
      }
      if (std::find(it0 + i + 1, it0 + end, v) != it0 + end) {
        repeatedVertex[v] = 1;
      }
    }
  }

  // Map from vertex to its adjacent corner (like a or b).
  std::vector<int32_t> vertexToAdjCorner(_vertexCount, -1);
  const auto& neighbors = _vertexToCorner.neighbors();

  // Visit all vertices.
  for (int32_t v0 = 0; v0 < _vertexCount; ++v0) {
    if (repeatedVertex[v0]) {
      continue;
    }
    // Visit all triangle corners adjacent to the current vertex.
    const auto start = _vertexToCorner.neighborsStartIndex(v0);
    const auto end = _vertexToCorner.neighborsEndIndex(v0);
    for (int32_t i = start; i < end; ++i) {
      // Visit two neighbor corners of the current triangle corner.
      const auto tc0 = neighbors[i];
      assert(_corners[tc0] == v0);

      for (int32_t j = 0; j < 2; ++j) {
        const auto tc1 = j == 0 ? next(tc0) : previous(tc0);
        const auto tc2 = j == 1 ? next(tc0) : previous(tc0);

        // continue if corner tc2 is already mapped
        if (_oppositeCorners[tc2] != -1) {
          continue;
        }

        const auto v1 = _corners[tc1];
        const auto v2 = _corners[tc2];

        // consider half-edge (v0, v1)

        // v1 < v0: do not map opposite corners twice
        // repeatedVertex[v1]: do not map across half-edge with a repeated vertex
        if (v1 < v0 || repeatedVertex[v1]) {
          continue;
        }

        // repeatedVertex[v0] and repeatedVertex[v1] are both false, hence the following must hold
        assert(v0 != v1);
        assert(v0 != v2);
        assert(v1 != v2);

        // Map the opposite corners as soon as a pair of corners is available.
        const auto tco = vertexToAdjCorner[v1] >> 1;
        if (tco < 0) {
          // make half-edge available for matching
          vertexToAdjCorner[v1] = 2 * tc2 + j;
        } else if ((vertexToAdjCorner[v1] & 1) == 1 - j) {
          // matching half-edge found
          assert(_oppositeCorners[tco] == -1);
          assert(_oppositeCorners[tc2] == -1);

          // set opposite corners
          _oppositeCorners[tc2] = tco;
          _oppositeCorners[tco] = tc2;

          // make matching half-edge unavailable for matching
          vertexToAdjCorner[v1] = -1;
        }
      }
    }

    // Clean up corner mapping for the current vertex and go to the next vertex.
    for (int32_t i = start; i < end; ++i) {
      const auto tc0 = neighbors[i];
      const auto tc1 = next(tc0);
      const auto tc2 = previous(tc0);
      const auto v1 = _corners[tc1];
      const auto v2 = _corners[tc2];

      vertexToAdjCorner[v1] = -1;
      vertexToAdjCorner[v2] = -1;
    }
  }
  return Error::OK;
}

Error
CornerTable::init(
  const std::vector<int32_t>& indices,
  const std::vector<int32_t>& facesStartIndices,
  const std::vector<int32_t>* faceOrder,
  const int32_t vertexCount)
{
  _vertexCount = vertexCount;

  auto ret = initCorners(indices, facesStartIndices, faceOrder);
  if (ret != Error::OK) {
    return Error::ATTRIBUTE_MESHPART_INVALID_INDICES;
  }

  ret = computeVertexToCorner();
  if (ret != Error::OK) {
    return Error::ATTRIBUTE_MESHPART_INVALID_INDICES;
  }

  ret = computeOppositeCorners(indices, facesStartIndices);
  if (ret != Error::OK) {
    return Error::ATTRIBUTE_MESHPART_INVALID_INDICES;
  }

  return computeEdgeTags();
}

Error
CornerTable::breakNonManifoldEdges() {
  // This function detects and breaks non-manifold edges that are caused by
  // folds in 1-ring neighborhood around a vertex. Non-manifold edges can occur
  // when the 1-ring surface around a vertex self-intersects in a common edge.
  // For example imagine a surface around a pivot vertex 0, where the 1-ring
  // is defined by vertices |1, 2, 3, 1, 4|. The surface passes edge <0, 1>
  // twice which would result in a non-manifold edge that needs to be broken.
  // For now all faces connected to these non-manifold edges are disconnected
  // resulting in open boundaries on the mesh. New vertices will be created
  // automatically for each new disjoint patch in the computeVertexCorners()
  // method.
  // Note that all other non-manifold edges are implicitly handled by the
  // function computeVertexCorners() that automatically creates new vertices
  // on disjoint 1-ring surface patches.

  std::vector<bool> visited_corners(cornerCount(), false);
  std::vector<std::pair<int32_t, int32_t>> sink_vertices;
  bool mesh_connectivity_updated = false;
  do {
    mesh_connectivity_updated = false;
    for (int32_t c = 0; c < cornerCount(); ++c) {
      if (visited_corners[c]) {
        continue;
      }
      sink_vertices.clear();

      // First swing all the way to find the left-most corner connected to the
      // corner's vertex.
      int32_t first_c = c;
      int32_t current_c = c;
      int32_t next_c;
      while (next_c = swingLeft(current_c),
             next_c != first_c && next_c != -1 &&
                 !visited_corners[next_c]) {
        current_c = next_c;
      }

      first_c = current_c;

      // Swing right from the first corner and check if all visited edges
      // are unique.
      do {
        visited_corners[current_c] = true;
        // Each new edge is defined by the pivot vertex (that is the same for
        // all faces) and by the sink vertex (that is the |next| vertex from the
        // currently processed pivot corner. I.e., each edge is uniquely defined
        // by the sink vertex index.
        const int32_t sink_c = next(current_c);
        const int32_t sink_v = _corners[sink_c];

        // Corner that defines the edge on the face.
        const int32_t edge_corner = previous(current_c);
        bool vertex_connectivity_updated = false;
        // Go over all processed edges (sink vertices). If the current sink
        // vertex has been already encountered before it may indicate a
        // non-manifold edge that needs to be broken.
        for (auto &&attached_sink_vertex : sink_vertices) {
          if (attached_sink_vertex.first == sink_v) {
            // Sink vertex has been already processed.
            const int32_t other_edge_corner = attached_sink_vertex.second;
            const int32_t opp_edge_corner = opposite(edge_corner);

            if (opp_edge_corner == other_edge_corner) {
              // We are closing the loop so no need to change the connectivity.
              continue;
            }

            // Break the connectivity on the non-manifold edge.
            // TODO(ostava): It may be possible to reconnect the faces in a way
            // that the final surface would be manifold.
            const int32_t opp_other_edge_corner =
                opposite(other_edge_corner);
            if (opp_edge_corner != -1) {
              setOpposite(opp_edge_corner, -1);
            }
            if (opp_other_edge_corner != -1) {
              setOpposite(opp_other_edge_corner, -1);
            }

            setOpposite(edge_corner, -1);
            setOpposite(other_edge_corner, -1);

            vertex_connectivity_updated = true;
            break;
          }
        }
        if (vertex_connectivity_updated) {
          // Because of the updated connectivity, not all corners connected to
          // this vertex have been processed and we need to go over them again.
          // TODO(ostava): This can be optimized as we don't really need to
          // iterate over all corners.
          mesh_connectivity_updated = true;
          break;
        }
        // Insert new sink vertex information <sink vertex index, edge corner>.
        std::pair<int32_t, int32_t> new_sink_vert;
        new_sink_vert.first = _corners[previous(current_c)];
        new_sink_vert.second = sink_c;
        sink_vertices.push_back(new_sink_vert);

        current_c = swingRight(current_c);
      } while (current_c != first_c && current_c != -1);
    }
  } while (mesh_connectivity_updated);
  return Error::OK;
}

Error
CornerTable::computeVertexCorners(int num_vertices)
{
  int32_t num_original_vertices_ = num_vertices;
  std::vector<int32_t> vertexToCorner(_vertexCount, -1);
  // Arrays for marking visited vertices and corners that allow us to detect
  // non-manifold vertices.
  std::vector<bool> visited_vertices(num_vertices, false);
  std::vector<bool> visited_corners(cornerCount(), false);

  auto isDegenerated = [&](int32_t f) {
    if (f == -1) {
      return true;
    }
    const int32_t v0 = 3 * f;
    const int32_t v1 = next(v0);
    const int32_t v2 = previous(v0);
    return (v0 == v1 || v0 == v2 || v1 == v2);
  };

  for (int32_t f = 0; f < originalFaceCount(); ++f) {
    const int32_t first_face_corner = 3 * f;
    // Check whether the face is degenerated. If so ignore it.
    if (isDegenerated(f)) {
      continue;
    }

    for (int k = 0; k < 3; ++k) {
      const int32_t c = first_face_corner + k;
      if (visited_corners[c]) {
        continue;
      }
      int32_t v = _corners[c];
      // Note that one vertex maps to many corners, but we just keep track
      // of the vertex which has a boundary on the left if the vertex lies on
      // the boundary. This means that all the related corners can be accessed
      // by iterating over the SwingRight() operator.
      // In case of a vertex inside the mesh, the choice is arbitrary.
      bool is_non_manifold_vertex = false;
      if (visited_vertices[v]) {
        // A visited vertex of an unvisited corner found. Must be a non-manifold
        // vertex.
        // Create a new vertex for it.
        vertexToCorner.push_back(-1);
        _nonManifoldVertexParents.push_back(v);
        visited_vertices.push_back(false);
        v = num_vertices++;
        is_non_manifold_vertex = true;
      }
      // Mark the vertex as visited.
      visited_vertices[v] = true;

      // First swing all the way to the left and mark all corners on the way.
      int32_t act_c = c;
      while (act_c != -1) {
        visited_corners[act_c] = true;
        // Vertex will eventually point to the left most corner.
        vertexToCorner[v] = act_c;
        if (is_non_manifold_vertex) {
          // Update vertex index in the corresponding face.
          _corners[act_c] = v;
        }
        act_c = swingLeft(act_c);
        if (act_c == c) {
          break;  // Full circle reached.
        }
      }
      if (act_c == -1) {
        // If we have reached an open boundary we need to swing right from the
        // initial corner to mark all corners in the opposite direction.
        act_c = swingRight(c);
        while (act_c != -1) {
          visited_corners[act_c] = true;
          if (is_non_manifold_vertex) {
            // Update vertex index in the corresponding face.
            _corners[act_c] = v;
          }
          act_c = swingRight(act_c);
        }
      }
    }
  }

  // Count the number of isolated (unprocessed) vertices.
  int32_t num_isolated_vertices_ = 0;
  for (bool visited : visited_vertices) {
    if (!visited) {
      ++num_isolated_vertices_;
    }
  }
  return Error::OK;
}

int32_t 
CornerTable::localFaceVertexIndex(int32_t cornerIndex) const
{
  const int32_t fi = faceIndex(cornerIndex);

  const int32_t firstCorner = _firstFaceCornerIndex[fi];
  const int32_t triIndex = (cornerIndex - firstCorner) / 3;
  const int32_t localIndexOnTriangle = (cornerIndex % 3);
  int32_t localVertexIndex;
  if (localIndexOnTriangle == 0) {
    localVertexIndex = 0;
  } else {
    localVertexIndex = triIndex + localIndexOnTriangle;
  }
  return localVertexIndex;
}

}  // namespace pmc
