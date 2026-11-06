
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

#include <lib/private/geometry/pmGeometrySlicePolygonFanDecoder.hpp>

namespace pmc {

Error
GeometrySlicePolygonFanDecoder::init()
{
  auto status = _decCtx.initVectors(_meshpartCtx.codedVertexCount());
  if (status != Error::OK) {
    return status;
  }

  const auto traversalStrategy =
    TraversalStrategy(_gsh.gsh_polygonfan_traversal_strategy);
  switch (traversalStrategy) {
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

  return GeometrySliceBaseDecoder::init();
}

Error
GeometrySlicePolygonFanDecoder::decodeSlice()
{
  auto& vertexCounter = _decCtx.vertexCounter;
  const auto vertexCount = _decCtx.vertexCounter +
    (_decCtx.sliceInfo.repeatedConnectedComponents
    ? _decCtx.repeatedCCvertexCount : _decCtx.sliceInfo.vertexCount);
  while (vertexCounter < vertexCount) {
    if (vertexCounter != _decCtx.sliceInitVertices.back()) {
      assert(!_decCtx.sliceInfo.repeatedConnectedComponents);
      _predictor->addToPredictorsCache(vertexCounter - 1);
    }
    // Using initVertex so that _decCtx.vertexCounter
    // is consistent with _encCtx.vertexCounter at this point.
    const auto initVertex = vertexCounter++;
    decodeVertexPosition(initVertex);
    addToPredictorsCache(initVertex);
    _traverser->addVertexToActiveList(initVertex);
    _traverser->insertVertexInPriorityQueue(initVertex);

    while (!_traverser->isPriorityQueueEmpty()) {
      const auto pivot = _traverser->nextPivot();

      _log << "\n\npivot " << pivot << " vertexCounter = " << vertexCounter
            << '\n';

      const auto priority = _traverser->priority(pivot);
      const auto ctxIndexPriority = diamondAngle2contextIndex(priority);
      auto isActive = [&traverser = *_traverser](int32_t v) -> bool {
        return v >= 0 && traverser.state(v);
      };
      auto ctxIndex =
        _decCtx.vertexNeighborhood[pivot].contextIndex(isActive);
      auto addFFan = _ad.decodeAddFFan0(ctxIndexPriority, ctxIndex);

      if (!addFFan && pivot == initVertex) {
        // First vertex of a component that is not connected to any face.
        // Must be isolated.
        _decCtx.isolatedVertices.push_back(initVertex);
      }

      _log << "\n\t addFFan0 = " << addFFan << " contextIndex = " << ctxIndex
            << '\n';

      while (addFFan) {
        int32_t config = -1;
        decodeFFanConnectivity(pivot, ctxIndex, config);
        decodeFFanPositions(config);
        decodeFFanRegEdges(pivot);
        updateFFanPriorities(pivot);
        ctxIndex = _decCtx.vertexNeighborhood[pivot].contextIndex(isActive);
        const auto priority = _traverser->priority(pivot);
        const auto ctxIndexPriority = diamondAngle2contextIndex(priority);
        addFFan = _ad.decodeAddFFan1(ctxIndexPriority);

        _log << "\n\t addFFan1 = " << addFFan
              << " contextIndex = " << ctxIndex << '\n';
        _log.flush();
      }
      _traverser->removeVertexFromActiveList(pivot);
    }
  }

  return Error::OK;
}


void
GeometrySlicePolygonFanDecoder::computeFaceIndices(const int32_t pivot)
{
  auto& indices = _meshpartCtx.indices();
  auto& indexCounter = _decCtx.indexCounter;
  const auto& ffanFaceDegrees = _decCtx.ffanFaceDegrees;
  const auto& ffanVertices = _decCtx.ffanVertices;
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  const auto ffanVertexCountMinusOne = ffanVertexCount - 1;
  for (int32_t i = 0, vcount = 0, findex = 0;
       i < ffanVertexCountMinusOne; ++i) {
    const auto v0 = ffanVertices[i];
    const auto v1 = ffanVertices[i + 1];
    if (vcount == 0) {
      vcount = ffanFaceDegrees[findex++] - 2;
      assert(indexCounter + 2 <= _meshpartCtx.codedIndexCount());
      indices[indexCounter++] = pivot;
      indices[indexCounter++] = v0;
    }
    assert(indexCounter + 1 <= _meshpartCtx.codedIndexCount());
    indices[indexCounter++] = v1;
    --vcount;
  }

  const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  for (auto faceIndex = _decCtx.ffanBeginIndex;
        faceIndex < _decCtx.ffanEndIndex; ++faceIndex) {
    const auto k0 = facesStartIndices[faceIndex];
    const auto k1 = facesStartIndices[faceIndex + 1];
    const auto faceDegree = k1 - k0;
    for (int32_t k = k0; k < k1; ++k) {
      _decCtx.updateVertexNeighbors(indices[k], faceIndex, faceDegree);
    }
  }
}

void
GeometrySlicePolygonFanDecoder::decodeFFanSize(const int32_t pivot)
{
  const auto priority = _traverser->priority(pivot);
  const auto ctxRunningDegree = _decCtx.runningVertexDegrees[pivot];
  const auto ctxIndex = GeometryArithmeticCodingContext::getffanSizeCtxIdx(
    priority, ctxRunningDegree);
  const auto ffanSize = _ad.decodeFFanSize(ctxRunningDegree, ctxIndex);
  _decCtx.ffanFaceDegrees.resize(ffanSize);
  _decCtx.ffanBeginIndex = _decCtx.faceCounter;
  _decCtx.ffanEndIndex = _decCtx.ffanBeginIndex + ffanSize;
}

void
GeometrySlicePolygonFanDecoder::decodeFFanFaceDegrees()
{
  auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  auto& faceCounter = _decCtx.faceCounter;
  auto& ffanFaceDegrees = _decCtx.ffanFaceDegrees;
  const auto ffanSize = int32_t(ffanFaceDegrees.size());
  int32_t ffanTriangleCount = 0;
  for (int32_t i = 0; i < ffanSize; ++i) {
    const auto faceDegree = decodeFaceDegree();
    ffanFaceDegrees[i] = faceDegree;
    facesStartIndices[faceCounter + 1] =
      facesStartIndices[faceCounter] + faceDegree;
    ++faceCounter;
    ffanTriangleCount += faceDegree - 2;
  }
  _decCtx.ffanVertices.resize(ffanTriangleCount + 1);
}

int32_t
GeometrySlicePolygonFanDecoder::decodeTFanConfig(
  const int32_t contextIndex,
  bool& isANew,
  bool& isBNew,
  bool& isAEqualRight,
  bool& isBEqualLeft)
{
  const auto config = _ad.decodeTFanConfig(contextIndex);
  switch (config) {
  case TFAN_CONFIG0:  // RL
    isANew = isBNew = false;
    isAEqualRight = isBEqualLeft = true;
    break;

  case TFAN_CONFIG1:  // R0
    isANew = false;
    isBNew = true;
    isAEqualRight = true;
    isBEqualLeft = false;
    break;

  case TFAN_CONFIG2:  // RX
    isANew = false;
    isBNew = false;
    isAEqualRight = true;
    isBEqualLeft = false;
    break;

  case TFAN_CONFIG3:  // 0L
    isANew = true;
    isBNew = false;
    isAEqualRight = false;
    isBEqualLeft = true;
    break;

  case TFAN_CONFIG4:  // 0X
    isANew = true;
    isBNew = false;
    isAEqualRight = false;
    isBEqualLeft = false;
    break;

  case TFAN_CONFIG5:  // XL
    isANew = false;
    isBNew = false;
    isAEqualRight = false;
    isBEqualLeft = true;
    break;

  case TFAN_CONFIG6:  // X0
    isANew = false;
    isBNew = true;
    isAEqualRight = false;
    isBEqualLeft = false;
    break;

  case TFAN_CONFIG7:  // 00
    isANew = isBNew = true;
    isAEqualRight = isBEqualLeft = false;
    break;

  default:
  case TFAN_CONFIG8:  // XX
    isANew = isBNew = false;
    isAEqualRight = isBEqualLeft = false;
    break;
  };
  return config;
}

int32_t
GeometrySlicePolygonFanDecoder::decodeTFanConnectivity(
  const int32_t pivot,
  const int32_t ctxIndex)
{
  const auto& pinfo = _decCtx.vertexNeighborhood[pivot];
  const auto right = pinfo.right;
  const auto left = pinfo.left;
  bool isANew, isBNew, isAEqualRight, isBEqualLeft;
  const auto config =
    decodeTFanConfig(ctxIndex, isANew, isBNew, isAEqualRight, isBEqualLeft);

  auto& ffanVertices = _decCtx.ffanVertices;
  auto& ffanVertexStates = _decCtx.ffanVertexStates;
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  const auto ffanVertexCountMinusOne = ffanVertexCount - 1;
  ffanVertexStates.assign(ffanVertexCount, 1);
  assert(ffanVertexStates.size() == size_t(ffanVertexCount));

  // update states for first and last vertices
  ffanVertexStates[0] = isANew;
  ffanVertexStates[ffanVertexCountMinusOne] = isBNew;

  // decode states of remaining vertices
  bool areAllRemainingVerticesNew = true;
  if (ffanVertexCount > 2) {
    const auto va = left >= 0 ? _traverser->priority(left) : 0;
    const auto vb = right >= 0 ? _traverser->priority(right) : 0;
    const auto ctx = diamondAngle2contextIndex(std::max(va, vb));
    areAllRemainingVerticesNew = _ad.decodeAllRemainingVerticesNew(ctx);
    if (!areAllRemainingVerticesNew) {
      bool areAllDecodedVerticesNew = true;
      for (int32_t i = 1; i < ffanVertexCountMinusOne; ++i) {
        if (i == ffanVertexCountMinusOne - 1 && areAllDecodedVerticesNew) {
          // no need to decode the last flag, we know it must be false
          ffanVertexStates[i] = 0;
          break;
        }
        ffanVertexStates[i] = _ad.decodeIsVertexNew();
        areAllDecodedVerticesNew &= ffanVertexStates[i];
      }
    }
  }

  auto& vertexCounter = _decCtx.vertexCounter;
  if (config == TFAN_CONFIG3 || config == TFAN_CONFIG5) {
    for (int32_t i = ffanVertexCountMinusOne; i >= 0; --i) {
      if (ffanVertexStates[i]) {
        _traverser->addVertexToActiveList(vertexCounter);
        ffanVertices[i] = vertexCounter++;
      }
    }
  } else {
    for (int32_t i = 0; i < ffanVertexCount; ++i) {
      if (ffanVertexStates[i]) {
        _traverser->addVertexToActiveList(vertexCounter);
        ffanVertices[i] = vertexCounter++;
      }
    }
  }

  auto& a = ffanVertices[0];
  auto& b = ffanVertices[ffanVertexCountMinusOne];

  // decode A
  if (isAEqualRight) {
    a = right;
  } else if (!isANew) {
    a = decodeVertexIndex(std::max(0, pivot - 1), 0);
  }

  // decode B
  if (isBEqualLeft) {
    b = left;
  } else if (!isBNew) {
    b = decodeVertexIndex(
      std::min(_meshpartCtx.codedVertexCount() - 1, pivot + 1), 0);
  }

  // decode remaining vertex indices
  if (!areAllRemainingVerticesNew) {
    int32_t predVertexIndices[2] = {a, b};
    if (ffanVertexCount == 3) {
      ffanVertices[1] = decodeVertexIndex(predVertexIndices);
    } else {
      for (int32_t i = 1; i < ffanVertexCountMinusOne; ++i) {
        if (ffanVertexStates[i]) {  // new vertex
          continue;
        }
        const auto vindex = decodeVertexIndex(predVertexIndices);
        ffanVertices[i] = vindex;
        predVertexIndices[0] = vindex;
      }
    }
  }
  return config;
}

void
GeometrySlicePolygonFanDecoder::decodeFFanConnectivity(
  const int32_t pivot,
  const int32_t ctxIndex,
  int32_t& config)
{
  decodeFFanSize(pivot);
  decodeFFanFaceDegrees();
  config = decodeTFanConnectivity(pivot, ctxIndex);
  computeFaceIndices(pivot);
  _decCtx.computePredictors(pivot, config, _meshpartCtx);
  computeRepeatedCCpredictors();
  _decCtx.updateNeighborhoodInfo(pivot);

  if (1) {
    const auto& ffanVertices = _decCtx.ffanVertices;
    const auto& ffanVertexStates = _decCtx.ffanVertexStates;
    const auto ffanSize = int32_t(_decCtx.ffanFaceDegrees.size());
    const auto ffanVertexCount = int32_t(ffanVertices.size());
    const auto ffanVertexCountMinusOne = ffanVertexCount - 1;
    for (int32_t i = 0; i < ffanVertexCountMinusOne; ++i) {
      const auto v0 = ffanVertices[i];
      const auto v1 = ffanVertices[i + 1];
      assert(v0 >= 0 && v1 >= 0);
      _log << "\t triangle -> " << pivot << ' ' << v0 << ' ' << v1 << '\n';
    }
    _log << "\t config = " << config << '\n';
    _log << "\t ffanSize = " << (ffanSize + 1) << '\n';
    const auto a = ffanVertices[0];
    const auto b = ffanVertices[ffanVertexCountMinusOne];
    _log << "\t a = " << a << '\n';
    _log << "\t b = " << b << '\n';
    const auto faceCounter0 = _decCtx.ffanBeginIndex;
    const auto faceCounter1 = _decCtx.ffanEndIndex;
    const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
    _log << "\t faceDegree[" << (ffanSize + 1) << "] = ";
    for (int32_t faceIndex = faceCounter0; faceIndex < faceCounter1;
         ++faceIndex) {
      const auto k0 = facesStartIndices[faceIndex];
      const auto k1 = facesStartIndices[faceIndex + 1];
      const auto faceDegree = k1 - k0;
      _log << faceDegree << ' ';
    }
    _log << '\n';
    _log << "\t ffan[" << ffanVertexCount << "] = ";
    for (int32_t i = 0; i < ffanVertexCount; ++i) {
      _log << ffanVertices[i] << " (" << int(ffanVertexStates[i]) << ") ";
    }
    _log << '\n';
    _log.flush();
  }
}

void
GeometrySlicePolygonFanDecoder::decodeFFanRegEdges(const int32_t pivot)
{
  if (!_decCtx.sliceInfo.connectivityRegularized) {
    return;
  }
  const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  auto& regularizedEdges = _meshpartCtx.regularizedEdges();

  for (int32_t faceIndex = _decCtx.ffanBeginIndex;
       faceIndex < _decCtx.ffanEndIndex; ++faceIndex) {
    const auto k0 = facesStartIndices[faceIndex];
    const auto k1 = facesStartIndices[faceIndex + 1];
    if (k1 - k0 == 4 && _ad.decodeRegularizedEdge(4)) {
      regularizedEdges[faceIndex] =
        _ad.decodeRegularizedEdge(_decCtx.last2RegEdgesDirection);
      _decCtx.updateLast2RegEdgesDirection(regularizedEdges[faceIndex]);
      ++_meshpartCtx.regEdgeCount();
    }
  }
}

void
GeometrySlicePolygonFanDecoder::decodeFFanPositions(const int32_t config)
{
  const auto& ffanVertexStates = _decCtx.ffanVertexStates;
  const auto& ffanVertices = _decCtx.ffanVertices;
  const auto ffanVertexCount = int32_t(ffanVertices.size());
  if (config == TFAN_CONFIG3 || config == TFAN_CONFIG5) {
    const int32_t ffanVertexCountMinusOne = ffanVertexCount - 1;
    for (int32_t i = ffanVertexCountMinusOne; i >= 0; --i) {
      if (ffanVertexStates[i]) {
        decodeVertexPosition(ffanVertices[i]);
      }
    }
  } else {
    for (int32_t i = 0; i < ffanVertexCount; ++i) {
      if (ffanVertexStates[i]) {
        decodeVertexPosition(ffanVertices[i]);
      }
    }
  }
}

void
GeometrySlicePolygonFanDecoder::updateFFanPriorities(const int32_t pivot)
{
  const auto& ffanVertices = _decCtx.ffanVertices;
  const auto& ffanFaceDegrees = _decCtx.ffanFaceDegrees;
  // update vertex priorities
  int32_t v = 0;
  if (_gsh.gsh_polygonfan_traversal_strategy == 0) {
    for (const auto faceDegree : ffanFaceDegrees) {
      const auto faceDegreeMinus1 = faceDegree - 1;
      _traverser->updatePriorities(pivot, faceDegree, -1, _meshpartCtx.positions());
      for (int32_t i = 0; i < faceDegreeMinus1; ++i, ++v) {
        _traverser->updatePriorities(ffanVertices[v], faceDegree, -1, _meshpartCtx.positions());
      }
      --v;
    }
  } else if (_gsh.gsh_polygonfan_traversal_strategy == 1) {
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
    if (_decCtx.ffanVertexStates[i]) {
      _traverser->insertVertexInPriorityQueue(ffanVertices[i]);
    } else {
      _traverser->updateVertexInPriorityQueue(ffanVertices[i]);
    }
  }
}


}  // namespace pmc
