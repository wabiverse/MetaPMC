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

#include <lib/private/geometry/pmGeometryStatistics.hpp>

#include <algorithm>

namespace pmc {

int32_t 
GeometryStatistics::vertexIndexInRepeatedCC(
  const int32_t vertexIndex,
  const int32_t sliceIndex,
  const int32_t relativeCCindexInSlice) const
{
  assert(sliceIndex >= 0 && sliceIndex < repeatedCCsliceCount());
  const auto counterInCC = vertexIndexToCounterInCC[vertexIndex];
  const auto ccIndex = repeatedCCindices[sliceIndex][relativeCCindexInSlice];
  const auto counter = connectedComponentsInfo[ccIndex].ccVerticesStart + counterInCC;
  return counterInCCToVertexIndex[counter];
}

int32_t 
GeometryStatistics::faceIndexInRepeatedCC(
  const int32_t faceIndex,
  const int32_t sliceIndex,
  const int32_t relativeCCindexInSlice) const
{
  assert(sliceIndex >= 0 && sliceIndex < repeatedCCsliceCount());
  const auto counterInCC = faceIndexToCounterInCC[faceIndex];
  const auto ccIndex = repeatedCCindices[sliceIndex][relativeCCindexInSlice];
  const auto counter = connectedComponentsInfo[ccIndex].ccFacesStart + counterInCC;
  return counterInCCTofaceIndex[counter];
}

Error
analyzeGeometry(
  const GeometryContext& geomCtx,
  GeometryEncodingContext& encCtx,
  GeometryStatistics& stats)
{
  const auto& meshpartInfo = geomCtx.geometryMeshpartInfo();
  const auto meshFaceTypeInt = int32_t(meshpartInfo.faceType);
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto& indices = geomCtx.indices();
  const auto& vertexToFace = geomCtx.vertexToFaceMap();
  const auto& adj = vertexToFace.neighbors();
  auto& connectedComponentsInfo = stats.connectedComponentsInfo;
  auto& vertexIndexToCounterInCC = stats.vertexIndexToCounterInCC;
  auto& counterInCCToVertexIndex = stats.counterInCCToVertexIndex;
  auto& faceIndexToCounterInCC = stats.faceIndexToCounterInCC;
  auto& counterInCCTofaceIndex = stats.counterInCCTofaceIndex;
  auto& indicesRelabeledCounterInCC = stats.indicesRelabeledCounterInCC;
  auto& faceCCindex = stats.faceCCindex;
  auto& vertexCCindex = stats.vertexCCindex;
  connectedComponentsInfo.reserve(100);
  connectedComponentsInfo.clear();
  vertexIndexToCounterInCC.resize(meshpartInfo.codedVertexCount);
  counterInCCToVertexIndex.resize(meshpartInfo.codedVertexCount);
  faceIndexToCounterInCC.resize(meshpartInfo.codedFaceCount);
  counterInCCTofaceIndex.resize(meshpartInfo.codedFaceCount);
  indicesRelabeledCounterInCC.resize(meshpartInfo.codedIndexCount);
  faceCCindex.assign(meshpartInfo.codedFaceCount, -1);
  vertexCCindex.assign(meshpartInfo.codedVertexCount, -1);
  int32_t vertexDegreeHistogram[16];
  int32_t faceDegreeHistogram[8];
  int32_t vertexCounter = 0;
  int32_t faceCounter = 0;
  int32_t indexCounter = 0;
  std::list<int32_t> lifo;
  for (int32_t vertexIndex = 0; vertexIndex < meshpartInfo.codedVertexCount; ++vertexIndex) {
    if (vertexCCindex[vertexIndex] != STATE_UNPROCESSED) {
      continue;
    }
    // new connected component
    const auto ccIndex = connectedComponentsInfo.size();
    connectedComponentsInfo.emplace_back();
    auto& ccInfo = connectedComponentsInfo.back();
    std::fill(vertexDegreeHistogram, vertexDegreeHistogram + 16, 0);
    if (meshFaceTypeInt > 1) {
      std::fill(faceDegreeHistogram, faceDegreeHistogram + 8, 0);
    }
    ccInfo.ccVerticesStart = vertexCounter;
    vertexIndexToCounterInCC[vertexIndex] = ccInfo.vertexCount++;
    counterInCCToVertexIndex[vertexCounter++] = vertexIndex;
    vertexCCindex[vertexIndex] = ccIndex;
    lifo.push_back(vertexIndex);
    while (!lifo.empty()) {
      const auto vindex = lifo.back();
      lifo.pop_back();
      const auto fstart = vertexToFace.neighborsStartIndex(vindex);
      const auto fend = vertexToFace.neighborsEndIndex(vindex);
      const auto vertexDegree = vertexToFace.neighborCount(vindex);
      ++vertexDegreeHistogram[std::min(15, vertexDegree)];
      for (int32_t f = fstart; f < fend; ++f) {
        const auto faceIndex = adj[f];
        if (faceCCindex[faceIndex] != STATE_UNPROCESSED) {
          continue;
        }
        faceCCindex[faceIndex] = ccIndex;
        if (!ccInfo.faceCount) {
          ccInfo.ccFacesStart = faceCounter;
          ccInfo.ccIndicesStart = indexCounter;
        }
        faceIndexToCounterInCC[faceIndex] = ccInfo.faceCount++;
        counterInCCTofaceIndex[faceCounter++] = faceIndex;
        const auto istart = facesStartIndices[faceIndex];
        const auto iend = facesStartIndices[faceIndex + 1];
        if (meshFaceTypeInt > 1) {
          const auto faceDegree = iend - istart;
          if (faceDegree < ccInfo.minFaceDegree) {
            ccInfo.minFaceDegree = faceDegree;
          }
          if (faceDegree > ccInfo.maxFaceDegree) {
            ccInfo.maxFaceDegree = faceDegree;
          }
          ++faceDegreeHistogram[std::min(7, faceDegree)];
        }
        for (int32_t i = istart; i < iend; ++i) {
          const auto vindex = indices[i];
          if (vertexCCindex[vindex] == STATE_UNPROCESSED) {
            vertexIndexToCounterInCC[vindex] = ccInfo.vertexCount++;
            counterInCCToVertexIndex[vertexCounter++] = vindex;
            vertexCCindex[vindex] = ccIndex;
            lifo.push_back(vindex);
          }
          indicesRelabeledCounterInCC[indexCounter++] = vertexIndexToCounterInCC[vindex];
        }
      }
    }
    // Finished a connected component
    ccInfo.indexCount =
      ccInfo.faceCount == 0 ? 0 : indexCounter - ccInfo.ccIndicesStart;
    auto maxPtr = std::max_element(vertexDegreeHistogram, vertexDegreeHistogram + 16);
    ccInfo.vertexDegreeModeCount = *maxPtr;
    ccInfo.vertexDegreeMode = maxPtr - vertexDegreeHistogram;
    if (meshFaceTypeInt > 1 && ccInfo.faceCount) {
      maxPtr = std::max_element(faceDegreeHistogram, faceDegreeHistogram + 8);
      ccInfo.faceDegreeModeCount = *maxPtr;
      ccInfo.faceDegreeMode = maxPtr - faceDegreeHistogram;
    }
  }

  if (meshFaceTypeInt < 2) {
    for (auto& ccInfo : connectedComponentsInfo) {
      if (ccInfo.faceCount) {
        ccInfo.minFaceDegree = ccInfo.maxFaceDegree = ccInfo.faceDegreeMode 
          = meshFaceTypeInt + 3;
        ccInfo.faceDegreeModeCount = ccInfo.faceCount;
      }
    }
  }
  faceCCindex.clear();

  return Error::OK;
}

}  // namespace pmc
