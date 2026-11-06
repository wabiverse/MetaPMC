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

#pragma once

#include <lib/private/pmCodecPrivate.hpp>

namespace pmc {

// A simple undirected graph that allows node collapses.
// Internally, the graph represents each undirected edge by a pair
// of directed edges. Each node stores the index of first outgoing
// edge in `_startIndices`. Each edge then stores the index of the
// sink node and the index of next outgoing edge from the same
// source node (`DirectedEdge::nextEdgeIndex`). If the edge is the
// last edge of the node, the `nextEdgeIndex` is -1.
class UndirectedGraph {
public:
  void init(const int32_t sz) { _startIndices.assign(sz, -1); }
  void addEdge(const int32_t node0, const int32_t node1)
  {
    // Each undirected edge is represented by two directed edges.
    addDirectedEdge(node0, node1);
    addDirectedEdge(node1, node0);
  }

  // Collapses `source` to `target`. All edges connected to `source` will be moved to
  // `target`. Note that this may result in duplicated edges.
  void collapseNodes(const int32_t source, const int32_t target)
  {
    assert(source != target);
    const int32_t startSourceEdgeIndex = _startIndices[source];
    int32_t sourceEdgeIndex = startSourceEdgeIndex;
    int32_t lastSourceEdgeIndex = -1;
    while (sourceEdgeIndex != -1) {
      const auto& e = _edges[sourceEdgeIndex];
      remapEdges(e.target, source, target);
      lastSourceEdgeIndex = sourceEdgeIndex;
      sourceEdgeIndex = e.nextEdgeIndex;
    }

    if (lastSourceEdgeIndex != -1) {
      _edges[lastSourceEdgeIndex].nextEdgeIndex = _startIndices[target];
      _startIndices[target] = _startIndices[source];
    }
    _startIndices[source] = -1;
  }

  bool isConnectedTo(const int32_t sourceNode, const int32_t targetNode) const
  {
    int32_t edgeIndex = _startIndices[sourceNode];
    while (edgeIndex != -1) {
      const auto& e = _edges[edgeIndex];
      if (e.target == targetNode) {
        return true;
      }
      edgeIndex = e.nextEdgeIndex;
    }
    return false;
  }

private:
  struct DirectedEdge {
    int32_t target = -1;
    int32_t nextEdgeIndex = -1;
  };
  void addDirectedEdge(const int32_t source, const int32_t target)
  {
    DirectedEdge de;
    de.target = target;
    if (_startIndices[source] != -1) {
      de.nextEdgeIndex = _startIndices[source];
    }
    _startIndices[source] = _edges.size();
    _edges.push_back(de);
  }

  void
  remapEdges(const int32_t node, const int32_t source, const int32_t target)
  {
    int32_t edgeIndex = _startIndices[node];
    while (edgeIndex != -1) {
      auto& e = _edges[edgeIndex];
      if (e.target == source) {
        e.target = target;
      }
      edgeIndex = e.nextEdgeIndex;
    }
  }
  std::vector<int32_t> _startIndices;
  std::vector<DirectedEdge> _edges;
};

}  // namespace pmc
