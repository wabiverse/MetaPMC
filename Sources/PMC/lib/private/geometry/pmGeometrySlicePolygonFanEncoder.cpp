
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

#include <lib/private/geometry/pmGeometrySlicePolygonFanEncoder.hpp>

namespace pmc {

Error
GeometrySlicePolygonFanEncoder::init(const GeometryEncodingParameters& params)
{
  auto status = _encCtx.initVectors(_meshpartCtx.codedVertexCount());
  if (status != Error::OK) {
    return status;
  }

  _traversalStrategy = params.traversalStrategy;
  switch (params.traversalStrategy) {
    case TraversalStrategy::CONNECTIVITY_GUIDED:
      _traverser = std::make_unique<GeometryConnectivityGuidedTraverser>();
      break;

    case TraversalStrategy::GEOMETRY_GUIDED:
      _traverser = std::make_unique<GeometryGeometryGuidedTraverser>();
      break;

    default: return Error::GEOMETRY_MESHPART_TRAVERSAL_MODE_NOT_SUPPORTED;
  }

  status = _traverser->init(_meshpartCtx.codedVertexCount());
  if (status != Error::OK) {
    return status;
  }

  return GeometrySliceBaseEncoder::init(params);
}

Error
GeometrySlicePolygonFanEncoder::encodeSlice()
{
  const auto vertexCount = _meshpartCtx.codedVertexCount();
  const auto& vmap = _reordering.vertexMap();
  const auto& ivmap = _reordering.inverseVertexMap();
  for (int32_t v = 0; v < vertexCount; ++v) {
    const auto vertexIndex = _sorter.vertexIndex(v);
    const auto ccIndex = _stats.vertexCCindex[vertexIndex];
    const auto sliceIndex = _encCtx.ccSliceIndex[ccIndex];
    const auto notFirstRepeatedCC = 
      _stats.repeatedCCs[ccIndex] >= 0 && 
      _stats.repeatedCCs[ccIndex] != ccIndex;
    if (sliceIndex != _encCtx.sliceCounter 
        || vmap[vertexIndex] != STATE_UNPROCESSED
        || notFirstRepeatedCC) {
      // Skip vertices satisfying any of the following conditions:
      //  1. vertices not in the current slice
      //  2. visited vertices
      //  3. vertices not in the first repeated CC (if applicable)
      continue;
    }
    if (_encCtx.vertexCounter != _encCtx.sliceInitVertices.back()) {
      assert(!_encCtx.sliceInfo.repeatedConnectedComponents);
      const auto prevVertexIndex = ivmap[_encCtx.vertexCounter - 1];
      _predictor->addToPredictorsCache(prevVertexIndex);
    }
    addVertex(vertexIndex);
    encodeVertexPosition(vertexIndex);
    addToPredictorsCache(vertexIndex);
    _traverser->insertVertexInPriorityQueue(vertexIndex);

    while (!_traverser->isPriorityQueueEmpty()) {
      const auto pivot = _traverser->nextPivot();

      _log << "\n\npivot " << vmap[pivot]
            << " vertexCounter = " << _encCtx.vertexCounter << '\n';

      computeFFans(pivot);
      const auto ffanCount = int32_t(_encCtx.ffanStartIndices.size()) - 1;
      assert(ffanCount >= 0);

      // compute context index based on local connectivity
      const auto addFFan0 = ffanCount > 0;
      const auto priority = _traverser->priority(pivot);
      const auto ctxIndexPriority = diamondAngle2contextIndex(priority);
      auto isActive = [&traverser = *_traverser, &vmap](int32_t v) -> bool {
        return v >= 0 && traverser.state(vmap[v]);
      };
      auto ctxIndex =
        _encCtx.vertexNeighborhood[pivot].contextIndex(isActive);
      _ae.encodeAddFFan0(addFFan0, ctxIndexPriority, ctxIndex);

      _log << "\n\t addFFan0 = " << addFFan0
            << " contextIndex = " << ctxIndex << '\n';

      int32_t ffanIndex = 0;
      while (ffanIndex < ffanCount) {
        int32_t config = -1;
        _encCtx.updateFFanBeginEndIndices(ffanIndex);
        encodeFFanConnectivity(pivot, ctxIndex, config);
        encodeFFanPositions(config);
        encodeFFanRegEdges(pivot);
        updateFFanPriorities(pivot);
        // compute context index based on local connectivity
        ctxIndex = _encCtx.vertexNeighborhood[pivot].contextIndex(isActive);
        const auto addFFan1 = ++ffanIndex < ffanCount;
        const auto priority = _traverser->priority(pivot);
        const auto ctxIndexPriority = diamondAngle2contextIndex(priority);
        _ae.encodeAddFFan1(addFFan1, ctxIndexPriority);

        _log << "\n\t addFFan1 = " << addFFan1
              << " contextIndex = " << ctxIndex << '\n';
        _log.flush();
      }
      _traverser->removeVertexFromActiveList(vmap[pivot]);
    }
  }

#if PMC_CODEC_DUMP_STATS
  for (int32_t ctxIndex = 0; ctxIndex < 5; ++ctxIndex) {
    const auto& freq = _freqs[ctxIndex];
    std::cout << "\n\t------- ctxIndex = " << ctxIndex << " ------- \n";
    int32_t j = 0;
    for (const auto& hist : freq) {
      double sumHist = 0.0;
      for (const auto& h : hist) {
        sumHist += h.second;
      }
      if (sumHist > 0.0) {
        std::cout << "\t\t shapeIndex = " << j++ << "(" << sumHist << ")\n";
        for (const auto& h : hist) {
          std::cout << "\t\t\t" << h.first << " -> " << h.second << " "
                    << 100.0 * h.second / sumHist << "%\n";
        }
        std::cout << '\n';
      }
    }
  }
#endif  // PMC_CODEC_DUMP_STATS

  return Error::OK;
}

void
GeometrySlicePolygonFanEncoder::computeFFans(const int32_t pivot)
{
  const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  const auto& vertexToFace = _meshpartCtx.vertexToFaceMap();
  const auto fstart = vertexToFace.neighborsStartIndex(pivot);
  const auto fend = vertexToFace.neighborsEndIndex(pivot);
  const auto& adj = vertexToFace.neighbors();
  const auto fcount = fend - fstart;
  auto& incidentFacesInfo = _encCtx.incidentFacesInfo;
  auto& indices = _meshpartCtx.indices();
  auto& regularizedEdges = _meshpartCtx.regularizedEdges();
  auto& faceVertices = _encCtx.faceVertices;
  auto& fmap = _reordering.faceMap();
  auto& facesRotations = _reordering.faceIndicesRotations();
  incidentFacesInfo.resize(fcount);
  int32_t unprocessed = 0;
  for (int32_t f = fstart; f < fend; ++f) {
    const auto faceIndex = adj[f];
    if (fmap[faceIndex] != STATE_UNPROCESSED) {
      continue;
    }
    auto& triInfo = incidentFacesInfo[unprocessed++];
    triInfo._faceIndex = faceIndex;
    const auto index0 = facesStartIndices[faceIndex];
    const auto index1 = facesStartIndices[faceIndex + 1];
    const auto faceDegree = index1 - index0;
    assert(faceDegree >= 3 && faceDegree < MaxFaceDegree);

    // find pivot index in current face
    int32_t pindex = index0;
    for (; pindex < index1 && indices[pindex] != pivot; ++pindex) {
      // do nothing
    }
    assert(pindex < index1);
    const auto rot = pindex - index0;
    if (rot) {  // rotate face vertices so pivot comes first
      faceVertices.resize(faceDegree);
      for (int32_t index = 0; index < faceDegree; ++index) {
        faceVertices[index] =
          indices[index0 + (index + rot) % faceDegree];
      }
      std::copy(
        faceVertices.begin(), faceVertices.end(), indices.begin() + index0);
      if (!regularizedEdges.empty() && regularizedEdges[faceIndex] >= 0) {
        assert(faceDegree == 4);
        regularizedEdges[faceIndex] = rot % 2;
      }
    }
    triInfo._right = indices[index0 + faceDegree - 1];
    triInfo._left = indices[index0 + 1];
    facesRotations[faceIndex] = rot;
  }
  incidentFacesInfo.resize(unprocessed);
  auto& ffanFaceIndices = _encCtx.ffanFaceIndices;
  auto& ffanStartIndices = _encCtx.ffanStartIndices;
  ffanFaceIndices.resize(unprocessed);
  ffanStartIndices.resize(1);
  int32_t ffanIndexCount = 0;
  ffanStartIndices[0] = 0;
  while (unprocessed > 0) {
    const auto& seedFaceInfo = incidentFacesInfo[--unprocessed];
    assert(fmap[seedFaceInfo._faceIndex] == STATE_UNPROCESSED);
    fmap[seedFaceInfo._faceIndex] = STATE_SELECTED;

    const auto start = ffanIndexCount;
    auto left = seedFaceInfo._left;
    auto right = seedFaceInfo._right;
    ffanFaceIndices[ffanIndexCount++] = seedFaceInfo._faceIndex;
    // find right neighbor
    for (int32_t i = unprocessed - 1; i >= 0; --i) {
      auto& current = incidentFacesInfo[i];
      if (current._left == right) {
        const auto faceIndex = current._faceIndex;
        assert(fmap[faceIndex] == STATE_UNPROCESSED);
        fmap[faceIndex] = STATE_SELECTED;
        ffanFaceIndices[ffanIndexCount++] = faceIndex;
        right = current._right;
        std::swap(current, incidentFacesInfo[unprocessed - 1]);
        i = --unprocessed;
      }
    }

    if (unprocessed > 0) {
      std::reverse(
        ffanFaceIndices.begin() + start,
        ffanFaceIndices.begin() + ffanIndexCount);
      // find left neighbor
      for (int32_t i = unprocessed - 1; i >= 0; --i) {
        auto& current = incidentFacesInfo[i];
        if (current._right == left) {
          const auto faceIndex = current._faceIndex;
          assert(fmap[faceIndex] == STATE_UNPROCESSED);
          fmap[faceIndex] = STATE_SELECTED;
          ffanFaceIndices[ffanIndexCount++] = faceIndex;
          left = current._left;
          std::swap(current, incidentFacesInfo[unprocessed - 1]);
          i = --unprocessed;
        }
      }
      std::reverse(
        ffanFaceIndices.begin() + start,
        ffanFaceIndices.begin() + ffanIndexCount);
    }
    ffanStartIndices.push_back(ffanIndexCount);
  }
}

void
GeometrySlicePolygonFanEncoder::computeFFanVertexCount()
{
  const auto& ffanFaceDegrees = _encCtx.ffanFaceDegrees;
  const auto faceType = _encCtx.sliceInfo.faceType;
  int32_t ffanTriangleCount = 0;
  if (faceType == MeshFaceType::TRIANGULAR) {
    ffanTriangleCount = int32_t(ffanFaceDegrees.size());
  } else if (faceType == MeshFaceType::QUADRILATERAL) {
    ffanTriangleCount = int32_t(2 * ffanFaceDegrees.size());
  } else {
    for (const auto faceDegree : ffanFaceDegrees) {
      ffanTriangleCount += faceDegree - 2;
    }
  }
  assert(ffanTriangleCount > 0);
  _encCtx.ffanVertices.resize(ffanTriangleCount + 1);
}

void
GeometrySlicePolygonFanEncoder::computeFFanVertices()
{
  const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  const auto& ffanFaceIndices = _encCtx.ffanFaceIndices;
  const auto i0 = _encCtx.ffanBeginIndex;
  const auto i1 = _encCtx.ffanEndIndex;
  const auto& indices = _meshpartCtx.indices();
  auto& ffanVertices = _encCtx.ffanVertices;
  for (int32_t i = i0, j = 0; i < i1; ++i) {
    const auto faceIndex = ffanFaceIndices[i];
    const auto k0 = facesStartIndices[faceIndex] + 1 + (i != i0);
    const auto k1 = facesStartIndices[faceIndex + 1];
    for (int32_t k = k0; k < k1; ++k) {
      ffanVertices[j++] = indices[k];
    }
  }

  // Update _encCtx.runningVertexDegrees and _encCtx.runningVertexNeighbors
  // for each vertex in the face-fan
  for (int32_t i = i0; i < i1; ++i) {
    const auto faceIndex = ffanFaceIndices[i];
    const auto k0 = facesStartIndices[faceIndex];
    const auto k1 = facesStartIndices[faceIndex + 1];
    const auto faceDegree = k1 - k0;
    for (int32_t k = k0; k < k1; ++k) {
      _encCtx.updateVertexNeighbors(indices[k], faceIndex, faceDegree);
    }
  }
}

void
GeometrySlicePolygonFanEncoder::computeFFanVertexStates(const bool reverseOrder)
{
  const auto& ffanVertices = _encCtx.ffanVertices;
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  const auto ffanVertexCountMinusOne = ffanVertexCount - 1;
  auto& ffanVertexStates = _encCtx.ffanVertexStates;
  ffanVertexStates.resize(ffanVertexCount);
  if (reverseOrder) {
    for (int32_t i = ffanVertexCountMinusOne; i >= 0; --i) {
      ffanVertexStates[i] = addVertex(ffanVertices[i]);
    }
  } else {
    for (int32_t i = 0; i < ffanVertexCount; ++i) {
      ffanVertexStates[i] = addVertex(ffanVertices[i]);
    }
  }
}

int32_t
GeometrySlicePolygonFanEncoder::computeTFanConfig(
  const bool isANew,
  const bool isBNew,
  const bool isAEqualRight,
  const bool isBEqualLeft)
{
  if (isAEqualRight && isBEqualLeft) {  // RL
    return TFAN_CONFIG0;
  } else if (isAEqualRight && isBNew) {  // R0
    return TFAN_CONFIG1;
  } else if (isAEqualRight && !isBNew) {  // RX
    return TFAN_CONFIG2;
  } else if (isANew && isBEqualLeft) {  // 0L
    return TFAN_CONFIG3;
  } else if (isANew && !isBNew) {  // 0X
    return TFAN_CONFIG4;
  } else if (!isANew && isBEqualLeft) {  // XL
    return TFAN_CONFIG5;
  } else if (!isANew && isBNew) {  // X0
    return TFAN_CONFIG6;
  } else if (isANew && isBNew) {  // 00
    return TFAN_CONFIG7;
  } else {
    return TFAN_CONFIG8;  // XX
  }
}

void
GeometrySlicePolygonFanEncoder::encodeFFanSize(const int32_t pivot)
{
  const auto ffanSizeMinusOne =
    _encCtx.ffanEndIndex - _encCtx.ffanBeginIndex - 1;
  const auto priority = _traverser->priority(pivot);
  const auto ctxRunningDegree = _encCtx.runningVertexDegrees[pivot];
  const auto ctxIndex = GeometryArithmeticCodingContext::getffanSizeCtxIdx(
    priority, ctxRunningDegree);
  _ae.encodeFFanSize(ffanSizeMinusOne, ctxRunningDegree, ctxIndex);
}

void
GeometrySlicePolygonFanEncoder::encodeFFanFaceDegrees()
{
  auto& ffanFaceDegrees = _encCtx.ffanFaceDegrees;
  const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  const auto& ffanFaceIndices = _encCtx.ffanFaceIndices;
  const auto i0 = _encCtx.ffanBeginIndex;
  const auto i1 = _encCtx.ffanEndIndex;
  const auto ffanSize = i1 - i0;
  ffanFaceDegrees.resize(ffanSize);
  for (int32_t f = 0, i = i0; i < i1; ++f, ++i) {
    const auto faceIndex = ffanFaceIndices[i];
    const auto k0 = facesStartIndices[faceIndex];
    const auto k1 = facesStartIndices[faceIndex + 1];
    const auto faceDegree = k1 - k0;
    assert(faceDegree >= 3);
    encodeFaceDegree(faceDegree);
    ffanFaceDegrees[f] = faceDegree;
  }

  for (int32_t i = i0; i < i1; ++i) {
    const auto faceIndex = ffanFaceIndices[i];
    assert(faceIndex >= 0 && faceIndex < _meshpartCtx.codedFaceCount());
    assert(_reordering.faceMap()[faceIndex] == STATE_SELECTED);
    addFace(faceIndex);
  }
}

void
GeometrySlicePolygonFanEncoder::encodeTFanConnectivity(
  const int32_t pivot,
  const int32_t contextIndex,
  int32_t& config)
{
  const auto& vmap = _reordering.vertexMap();
  const auto mpivot = vmap[pivot];

  // compute number of vertices in the current face fan
  computeFFanVertexCount();

  // compute face fan vertices
  computeFFanVertices();

  // compute face fan vertex states
  const auto& ffanVertices = _encCtx.ffanVertices;
  const auto& pinfo = _encCtx.vertexNeighborhood[pivot];
  const auto right = pinfo.right;
  const auto left = pinfo.left;
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  const auto ffanVertexCountMinusOne = ffanVertexCount - 1;
  const bool reverseOrder =
    ffanVertices[0] != right && ffanVertices[ffanVertexCountMinusOne] == left;
  computeFFanVertexStates(reverseOrder);

  const auto& ffanVertexStates = _encCtx.ffanVertexStates;
  const auto a = ffanVertices[0];
  const auto b = ffanVertices[ffanVertexCountMinusOne];
  const bool isANew = ffanVertexStates[0];
  const bool isBNew = ffanVertexStates[ffanVertexCountMinusOne];
  const bool isAEqualRight = !isANew && a == right;
  const bool isBEqualLeft = !isBNew && b == left;
  config = computeTFanConfig(isANew, isBNew, isAEqualRight, isBEqualLeft);
  _ae.encodeTFanConfig(config, contextIndex);
  assert(reverseOrder || (config != TFAN_CONFIG3 && config != TFAN_CONFIG5));

  // encode states of remaining vertices
  bool areAllRemainingVerticesNew = true;
  if (ffanVertexCount > 2) {
    for (int32_t i = 1;
         i < ffanVertexCountMinusOne && areAllRemainingVerticesNew; ++i) {
      areAllRemainingVerticesNew &= ffanVertexStates[i];
    }
    const auto va = left >= 0 ? _traverser->priority(left) : 0;
    const auto vb = right >= 0 ? _traverser->priority(right) : 0;
    const auto ctx = diamondAngle2contextIndex(std::max(va, vb));

    _ae.encodeAllRemainingVerticesNew(areAllRemainingVerticesNew, ctx);
    if (!areAllRemainingVerticesNew && ffanVertexCount > 3) {
      bool areAllEncodedVerticesNew = true;
      for (int32_t i = 1; i < ffanVertexCountMinusOne; ++i) {
        if (i == ffanVertexCountMinusOne - 1 && areAllEncodedVerticesNew) {
          // no need to encode the last flag, we know it must be false
          break;
        }
        _ae.encodeIsVertexNew(ffanVertexStates[i]);
        areAllEncodedVerticesNew &= ffanVertexStates[i];
      }
    }
  }

  // encode first vertex index
  const auto ma = vmap[a];
  const auto mb = vmap[b];

  if (!isAEqualRight && !isANew) {
    encodeVertexIndex(ma, std::max(0, mpivot - 1));
  }

  // encode last vertex index
  if (!isBEqualLeft && !isBNew) {
    encodeVertexIndex(
      mb, std::min(_meshpartCtx.codedVertexCount() - 1, mpivot + 1));
  }

  // encode remaining vertex indices
  if (!areAllRemainingVerticesNew) {
    int32_t predVertexIndices[2] = {ma, mb};
    if (ffanVertexCount == 3) {
      encodeVertexIndex(vmap[ffanVertices[1]], predVertexIndices);
    } else {
      for (int32_t i = 1; i < ffanVertexCountMinusOne; ++i) {
        if (ffanVertexStates[i]) {  // new vertex
          continue;
        }
        const auto mi = vmap[ffanVertices[i]];
        encodeVertexIndex(mi, predVertexIndices);
        predVertexIndices[0] = mi;
      }
    }
  }
}

void
GeometrySlicePolygonFanEncoder::encodeFFanConnectivity(
  const int32_t pivot,
  const int32_t contextIndex,
  int32_t& config)
{
  encodeFFanSize(pivot);
  encodeFFanFaceDegrees();
  encodeTFanConnectivity(pivot, contextIndex, config);
  _encCtx.computePredictors(pivot, config, _meshpartCtx);
  computeRepeatedCCpredictors();
  _encCtx.updateNeighborhoodInfo(pivot);

  if (1) {
    const auto& vmap = _reordering.vertexMap();
    const auto& ffanVertices = _encCtx.ffanVertices;
    const auto& ffanVertexStates = _encCtx.ffanVertexStates;
    const auto ffanVertexCount = int32_t(ffanVertices.size());
    const auto ffanVertexCountMinusOne = ffanVertexCount - 1;
    for (int32_t i = 0; i < ffanVertexCountMinusOne; ++i) {
      const auto v0 = ffanVertices[i];
      const auto v1 = ffanVertices[i + 1];
      assert(v0 >= 0 && v1 >= 0);
      _log << "\t triangle -> " << vmap[pivot] << ' ' << vmap[v0] << ' '
           << vmap[v1] << '\n';
    }
    const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
    const auto& ffanFaceIndices = _encCtx.ffanFaceIndices;
    const auto i0 = _encCtx.ffanBeginIndex;
    const auto i1 = _encCtx.ffanEndIndex;
    const auto ffanSize = i1 - i0;
    _log << "\t config = " << config << '\n';
    _log << "\t ffanSize = " << (ffanSize + 1) << '\n';
    const auto a = ffanVertices[0];
    const auto b = ffanVertices[ffanVertexCountMinusOne];
    _log << "\t a = " << vmap[a] << '\n';
    _log << "\t b = " << vmap[b] << '\n';
    _log << "\t faceDegree[" << (ffanSize + 1) << "] = ";
    for (int32_t i = i0; i < i1; ++i) {
      const auto faceIndex = ffanFaceIndices[i];
      const auto k0 = facesStartIndices[faceIndex];
      const auto k1 = facesStartIndices[faceIndex + 1];
      const auto faceDegree = k1 - k0;
      _log << faceDegree << ' ';
    }
    _log << '\n';
    _log << "\t ffan[" << ffanVertexCount << "] = ";
    for (int32_t i = 0; i < ffanVertexCount; ++i) {
      _log << vmap[ffanVertices[i]] << " (" << int(ffanVertexStates[i])
           << ") ";
    }
    _log << '\n';
    _log.flush();
  }
}

void
GeometrySlicePolygonFanEncoder::encodeFFanRegEdges(const int32_t pivot)
{
  if (!_encCtx.sliceInfo.connectivityRegularized) {
    return;
  }
  const auto& ffanFaceIndices = _encCtx.ffanFaceIndices;
  const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  const auto& regularizedEdges = _meshpartCtx.regularizedEdges();

  for (int32_t i = _encCtx.ffanBeginIndex; i < _encCtx.ffanEndIndex; ++i) {
    const auto faceIndex = ffanFaceIndices[i];
    const auto k0 = facesStartIndices[faceIndex];
    const auto k1 = facesStartIndices[faceIndex + 1];
    if (k1 - k0 == 4) {
      const auto reg = regularizedEdges[faceIndex] >= 0;
      _ae.encodeRegularizedEdge(reg, 4);
      if (reg) {
        _ae.encodeRegularizedEdge(
          regularizedEdges[faceIndex], _encCtx.last2RegEdgesDirection);
        _encCtx.updateLast2RegEdgesDirection(regularizedEdges[faceIndex]);
      }
    }
  }
}

void
GeometrySlicePolygonFanEncoder::encodeFFanPositions(const int32_t config)
{
  const auto& ffanVertexStates = _encCtx.ffanVertexStates;
  const auto& ffanVertices = _encCtx.ffanVertices;
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  if (config == TFAN_CONFIG3 || config == TFAN_CONFIG5) {
    const int32_t ffanVertexCountMinusOne = ffanVertexCount - 1;
    for (int32_t i = ffanVertexCountMinusOne; i >= 0; --i) {
      if (ffanVertexStates[i]) {
        encodeVertexPosition(ffanVertices[i]);
      }
    }
  } else {
    for (int32_t i = 0; i < ffanVertexCount; ++i) {
      if (ffanVertexStates[i]) {
        encodeVertexPosition(ffanVertices[i]);
      }
    }
  }
}

void
GeometrySlicePolygonFanEncoder::updateFFanPriorities(const int32_t pivot)
{
  const auto& ffanVertices = _encCtx.ffanVertices;
  const auto& ffanFaceDegrees = _encCtx.ffanFaceDegrees;
  // update vertex priorities
  int32_t v = 0;
  if (_traversalStrategy == TraversalStrategy::CONNECTIVITY_GUIDED) {
    for (const auto faceDegree : ffanFaceDegrees) {
      const auto faceDegreeMinus1 = faceDegree - 1;
      _traverser->updatePriorities(pivot, faceDegree, -1, _meshpartCtx.positions());
      for (int32_t i = 0; i < faceDegreeMinus1; ++i, ++v) {
        _traverser->updatePriorities(ffanVertices[v], faceDegree, -1, _meshpartCtx.positions());
      }
      --v;
    }
  } else if (_traversalStrategy == TraversalStrategy::GEOMETRY_GUIDED) {
    for (const auto faceDegree : ffanFaceDegrees) {
      const auto faceDegreeMinus3 = faceDegree - 3;
      _traverser->updatePriorities(
        ffanVertices[v + faceDegree - 2], pivot, ffanVertices[v], _meshpartCtx.positions());
      _traverser->updatePriorities(
        pivot, ffanVertices[v], ffanVertices[v + 1], _meshpartCtx.positions());
      ++v;
      for (int32_t i = 0; i < faceDegreeMinus3; ++i, ++v) {
        _traverser->updatePriorities(
          ffanVertices[v - 1], ffanVertices[v], ffanVertices[v + 1], _meshpartCtx.positions());
      }
      _traverser->updatePriorities(
        ffanVertices[v - 1], ffanVertices[v], pivot, _meshpartCtx.positions());
    }
  }
  // update priority queue
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  for (int32_t i = 0; i < ffanVertexCount; ++i) {
    if (_encCtx.ffanVertexStates[i]) {
      _traverser->insertVertexInPriorityQueue(ffanVertices[i]);
    } else {
      _traverser->updateVertexInPriorityQueue(ffanVertices[i]);
    }
  }
}

}  // namespace pmc
