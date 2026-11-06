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
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmCircularBuffer.hpp>

namespace pmc {
struct GeometryDecodingContext {
  // Called in GeometryDecoder::init
  Error init();

  // Called in GeometrySlicePolygonFan*coder::init()
  Error initVectors(const int32_t vertexCount);

  // Identify vertices whose positions can be
  // predicted by within-parallelogram predictions,
  // and set predictionNeighborhoods for those vertices.
  void computeWithinParaPredictors(
    const int32_t pivot,
    const int32_t config,
    GeometryContext& geomCtx);

  // Identify vertices whose positions can be
  // predicted by quad-tromino predictions,
  // and set predictionNeighborhoods for those vertices.
  void
  computeQuadTrominoPredictors(const int32_t pivot, GeometryContext& geomCtx);

  // Identifies vertices suitable for making a hexagon prediction.
  void computeHexagonPredictors(const int32_t pivot, GeometryContext& geomCtx);

  void computePredictors(
    const int32_t pivot,
    const int32_t config,
    GeometryContext& geomCtx);

  void updateNeighborhoodInfo(const int32_t pivot);

  void updateVertexNeighbors(
    const int32_t vertexIndex,
    const int32_t faceIndex,
    const int32_t faceDegree);

  void updateLast2RegEdgesDirection(const int32_t currentRegEdgesDirection);

  // counters
  int32_t sliceCounter;
  int32_t vertexCounter;
  int32_t faceCounter;
  int32_t indexCounter; // used for decoding

  // The number of vertices in one of repeated CCs.
  int32_t repeatedCCvertexCount;

  // Beginning and ending indices of the current ffan.
  int32_t ffanBeginIndex;
  int32_t ffanEndIndex;

  // The counter of the initial vertex/face of each slice
  std::list<int32_t> sliceInitVertices;
  std::list<int32_t> sliceInitFaces;
  std::list<int32_t> sliceInitIndices; // used for decoding repeated CCs
  std::list<int32_t> sliceCCcounts; // used for decoding repeated CCs

  // local buffers
  std::vector<int32_t> ffanFaceDegrees;
  std::vector<int32_t> ffanVertices;
  std::vector<uint8_t> ffanVertexStates;

  std::vector<VertexNeighborhoodInfo> vertexNeighborhood;

  // runningVertexDegrees captures running vertex degrees.
  // abs(runningVertexDegrees[i]) is the number of 
  // visited incident faces of vertex i,
  // which is the running degree of vertex i. 
  // A negative running degree means that
  // not all visited incident faces of the vertex are quads.
  std::vector<int32_t> runningVertexDegrees;
  // runningVertexNeighbors captures visited incident faces.
  std::vector<std::array<int32_t, 6>> runningVertexNeighbors;

  // List of isolated vertices encountered during decoding.
  std::vector<int32_t> isolatedVertices;

  // Connectivity regularization.
  int32_t last2RegEdgesDirection = 0;

  // Delta index used to identify the previous duplicate position.
  int32_t lastDeltaIndex;

  // Info for coding each geometry slice.
  GeometrySliceInfo sliceInfo;

  // The most recent residuals of the the more accurate predictors.
  CircularBuffer<GVec, 3> accurateResidualHistory;
};

struct GeometryEncodingContext : GeometryDecodingContext {
  struct FaceInfo {
    int32_t _faceIndex = -1;
    int32_t _left = -1;
    int32_t _right = -1;
  };

  // Called in GeometryEncoder::init
  Error init();

  int32_t sliceCount() const { return sliceAdaptiveStrategies.size(); }

  void updateFFanBeginEndIndices (const int32_t ffanIndex) {
    ffanBeginIndex = ffanStartIndices[ffanIndex];
    ffanEndIndex = ffanStartIndices[ffanIndex + 1];
  }

  Adjacency<int32_t> prevVertices;
  Adjacency<int32_t> nextVertices;

  // local buffers
  std::vector<int32_t> faceVertices;
  std::vector<int32_t> ffanFaceIndices;
  std::vector<int32_t> ffanStartIndices;
  std::vector<FaceInfo> incidentFacesInfo;

  std::vector<int32_t> uniquePositionMap;
  std::vector<int32_t> duplicatedPositionMap;
  
  // ccSliceIndices[i] = j means the i-th CC belongs to the j-th slice
  std::vector<int32_t> ccSliceIndex;

  struct AdaptiveStrategies {
    static constexpr GeometryIndicesCodingStrategy indicesCodingStrategy {};
    TraversalStrategy traversalStrategy;

    bool operator==(const AdaptiveStrategies &) const = default;
  };

  // Coding strategy for each CC
  std::vector<AdaptiveStrategies> ccAdaptiveStrategies;
  // Coding strategy for each slice
  std::vector<AdaptiveStrategies> sliceAdaptiveStrategies;
};

}  // namespace pmc
