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

#include <lib/private/geometry/pmGeometryCodingContext.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>

namespace pmc {

struct ConnectedComponentInfo {
  int32_t vertexCount {0};
  int32_t faceCount {0};
  int32_t indexCount {0};
  int32_t minFaceDegree {INT32_MAX};
  int32_t maxFaceDegree {0};
  int32_t faceDegreeMode {0};
  int32_t faceDegreeModeCount {0};
  int32_t vertexDegreeMode {0};
  int32_t vertexDegreeModeCount {0};
  int32_t ccVerticesStart {-1};
  int32_t ccFacesStart {-1};
  int32_t ccIndicesStart {-1};
};

struct GeometryStatistics {
  int32_t ccCount() const { 
    return connectedComponentsInfo.size();
  }

  // Number of slices of repeated CCs.
  int32_t repeatedCCsliceCount() const { 
    return repeatedCCindices.size();
  }

  // @param vertexIndex the index of a vertex in the first repeated CC
  // @param sliceIndex the index of a slice with repeated CCs
  // @param relativeCCindexInSlice the relative index of a repeated CC in a slice
  int32_t vertexIndexInRepeatedCC(
    const int32_t vertexIndex,
    const int32_t sliceIndex,
    const int32_t relativeCCindexInSlice) const;

  // @param faceIndex the index of a face in the first repeated CC
  // @param sliceIndex the index of a slice with repeated CCs
  // @param relativeCCindexInSlice the relative index of a repeated CC in a slice
  int32_t faceIndexInRepeatedCC(
    const int32_t faceIndex,
    const int32_t sliceIndex,
    const int32_t relativeCCindexInSlice) const;

  std::vector<ConnectedComponentInfo> connectedComponentsInfo;
  // vertexCCindex[i] = j means the i-th vertex belongs to the j-th cc
  std::vector<int32_t> vertexCCindex;
  std::vector<int32_t> faceCCindex;
  std::vector<int32_t> vertexIndexToCounterInCC;
  std::vector<int32_t> counterInCCToVertexIndex;
  std::vector<int32_t> faceIndexToCounterInCC;
  std::vector<int32_t> counterInCCTofaceIndex;
  std::vector<int32_t> indicesRelabeledCounterInCC;

  // If repeatedCCs[i] < 0, i-th CC is not repeated; otherwise:
  //   If repeatedCCs[i] == i, i-th CC is the first repeated CC in a slice.
  //   If repeatedCCs[i] != i, i-th CC is a non-first repeated CC in a slice.
  std::vector<int32_t> repeatedCCs;
  // repeatedCCindices[i] contains the indices of repeated CCs in the i-th slice.
  std::vector<std::vector<int32_t>> repeatedCCindices;
};

Error analyzeGeometry(
  const GeometryContext& geomCtx,
  GeometryEncodingContext& encCtx,
  GeometryStatistics& stats);

}  // namespace pmc
