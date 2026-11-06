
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

#include <lib/private/geometry/pmGeometrySliceEncoder.hpp>

namespace pmc {

Error
GeometrySliceBaseEncoder::initLog()
{
  const auto& info = _meshpartCtx.geometryMeshpartInfo();

  if (_log.is_open()) {
    _log.close();
  }

  _log.open(toLogFileName(
    "genc_", info.frameOrderCount, info.meshpartId, _encCtx.sliceCounter));

  return Error::OK;
}

Error
GeometrySliceBaseEncoder::init(const GeometryEncodingParameters& params)
{
  // Initializations used for both polygon-fan 
  // and dual-degree encoders can be put here.
  if (_meshpartCtx.hasDeduplicatedValues()) {
    // Make sure each slice is independently coded.
    _encCtx.lastDeltaIndex = 0;
    std::fill(
      _encCtx.duplicatedPositionMap.begin(),
      _encCtx.duplicatedPositionMap.end(),
      -1);
  }

  switch (params.predictionStrategy) {
    case PredictionStrategy::LINEAR:
      _predictor = std::make_unique<GeometryLinearPredictor>(_meshpartCtx);
      break;

    default: return Error::GEOMETRY_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  }

  const auto ccCount = 
    _encCtx.sliceInfo.repeatedConnectedComponents
    ? _encCtx.sliceInfo.ccCount : 1;

  return _predictor->init(
    params.singlewayPredictionLog2UpdatePeriod,
    params.multiwayPredictionLog2UpdatePeriod,
    params.singlewayPredictorRunningWeightsLog2UpdatePeriod,
    params.multiwayPredictorRunningWeightsLog2UpdatePeriod,
    params.singlewayPredictorInitialWeightsPresent,
    params.singlewayPredictorInitialWeights,
    params.multiwayPredictorInitialWeightsPresent,
    params.multiwayPredictorInitialWeights,
    params.predictionRefinementLog2Threshold,
    params.translationRefinementLog2Threshold,
    params.translationRefinementCostLog2UpdateCount,
    ccCount);
}

Error 
GeometrySliceBaseEncoder::encodeSliceHeader(
  const SequenceParameterSet& sps,
  const GeometryIntraMeshpartHeader& gmph,
  ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params) const
{
  const auto& sliceInfo = _encCtx.sliceInfo;
  GeometryIntraSliceHeader gsh;

  if (_encCtx.sliceCount() > 1) {
    gsh.gsh_num_vertices_minus1 = sliceInfo.vertexCount - 1;
    gsh.gsh_num_faces = sliceInfo.faceCount;
    const auto minFaceDegree =
      sliceInfo.faceType == MeshFaceType::QUADRILATERAL ? 4 : 3;
    gsh.gsh_num_indices_delta =
      sliceInfo.indexCount - minFaceDegree * sliceInfo.faceCount;
  }
  gsh.gsh_face_type = int32_t(sliceInfo.faceType);
  
  // gsh_prediction_info_present_flag needs to be set for each slice
  if (gsh.gsh_prediction_info_present_flag) {
    gsh.gsh_prediction_strategy = int32_t(params.predictionStrategy);
    gsh.gsh_singleway_prediction_log2_update_period =
      params.singlewayPredictionLog2UpdatePeriod;
    gsh.gsh_singleway_prediction_initial_weights_present = 
      params.singlewayPredictorInitialWeightsPresent;
    if (gsh.gsh_singleway_prediction_initial_weights_present) {
      for (int32_t k = 0; k < 2; ++k) {
        gsh.gsh_singleway_prediction_initial_weights[k] = 
          params.singlewayPredictorInitialWeights[k];
      }
    }
    gsh.gsh_multiway_prediction_log2_update_period =
      params.multiwayPredictionLog2UpdatePeriod;
    gsh.gsh_multiway_prediction_initial_weights_present = 
      params.multiwayPredictorInitialWeightsPresent;
    if (gsh.gsh_multiway_prediction_initial_weights_present) {
      for (int32_t k = 0; k < 2; ++k) {
        gsh.gsh_multiway_prediction_initial_weights[k] = 
          params.multiwayPredictorInitialWeights[k];
      }
    }
  }
  
  // gsh_binarization_info_present_flag needs to be set for each slice
  gsh.gsh_binarization_info_present_flag =
    params.groupCtx != gmph.gmph_group_context_mode
    || params.flipSign != gmph.gmph_flip_sign_mode;
  if (gsh.gsh_binarization_info_present_flag) {
    gsh.gsh_group_context_mode = params.groupCtx;
    gsh.gsh_flip_sign_mode = params.flipSign;
  }

  gsh.gsh_connectivity_regularized = sliceInfo.connectivityRegularized;

  if (!sliceInfo.repeatedConnectedComponents)
    gsh.gsh_num_repeated_connected_components = 0;
  else {
    gsh.gsh_num_repeated_connected_components = sliceInfo.ccCount - 1;
    gsh.gsh_prediction_refinement_log2_threshold =
      params.predictionRefinementLog2Threshold;
    gsh.gsh_translation_refinement_cost_log2_update_count = 
      params.translationRefinementCostLog2UpdateCount;
  }

  const auto& strategy = _encCtx.sliceAdaptiveStrategies[_encCtx.sliceCounter];
  gsh.gsh_polygonfan_traversal_strategy = int32_t(strategy.traversalStrategy);
  gsh.gsh_quad_dominated = sliceInfo.quadDominated;

  HighLevelSyntaxWriter hlsWriter;
  return hlsWriter.writeGeometrySliceHeader(sps, gmph, gsh, outputBuffer);
}

Error
GeometrySliceBaseEncoder::encode(
  const SequenceParameterSet& sps,
  const GeometryIntraMeshpartHeader& gmph,
  ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params)
{
  _status = initLog();
  if (_status != Error::OK) {
    return _status;
  }

  _status = init(params);
  if (_status != Error::OK) {
    return _status;
  }

  // output buffer copy before writing the slice header
  ByteBuffer outputBuffer0 = outputBuffer;

  // encode slice header
  _status = encodeSliceHeader(sps, gmph, outputBuffer, params);
  if (_status != Error::OK) {
    return _status;
  }

  // start entropy encoder
  _status = _ae.start(
    outputBuffer, _meshpartCtx, _encCtx.sliceInfo,
    params.groupCtx, params.flipSign);
  if (_status != Error::OK) {
    return _status;
  }

  // encode slice
  _status = encodeSlice();
  if (_status != Error::OK) {
    return _status;
  }

  // stop entropy encoder
  _status = _ae.stop(outputBuffer);
  if (_status != Error::OK) {
    return _status;
  }

  _status = fillRepeatedCCreordering();

  return _status;
}

void
GeometrySliceBaseEncoder::encodeFaceDegree(const int32_t faceDegree)
{
  switch (_encCtx.sliceInfo.faceType) {
    case MeshFaceType::TRIANGULAR:
      assert(faceDegree == 3);
      break;
    
    case MeshFaceType::QUADRILATERAL:
      assert(faceDegree == 4);
      break;
    
    case MeshFaceType::TRIANGULAR_QUADRILATERAL:
      _ae.encodeIsQuadFace(faceDegree == 4);
      break;
    
    case MeshFaceType::POLYGONAL:
      _ae.encodeFaceDegree(faceDegree);
      break;
    
    default: return;
  }
}

void
GeometrySliceBaseEncoder::encodeVertexIndex(
  const int32_t vertexIndex,
  const int32_t predVertexIndex,
  const int32_t localIndex,
  const int32_t ctxIndex)
{
  _ae.encodeVertexLocalIndex(localIndex, ctxIndex);
  if (localIndex == 0 && !_traverser->state(predVertexIndex)) {
    _ae.encodeVertexIndexDirection(vertexIndex < predVertexIndex);
  }

  const auto direction = vertexIndex < predVertexIndex;
  _log << "\t vindex start=" << predVertexIndex << " -> target=" << vertexIndex
       << " i=" << localIndex << " d=" << direction << '\n';
}

void
GeometrySliceBaseEncoder::encodeVertexIndex(
  const int32_t vertexIndex, const int32_t (&predVertexIndices)[2])
{
  int32_t localIndices[2];
  int32_t bits[2];
  for (int32_t p = 0; p < 2; ++p) {
    const auto ctxIndex = 1 + p;
    const auto pindex = predVertexIndices[p];
    const auto lindex = _traverser->computeLocalIndex(pindex, vertexIndex);
    const auto isPredVertexActive = _traverser->state(pindex);
    const auto direction = vertexIndex < pindex;
    bits[p] = _ae.estimateVertexIndexBits(
      lindex, p, ctxIndex, isPredVertexActive, direction);
    localIndices[p] = lindex;
  }
  const auto predIndex = bits[0] > bits[1];  // choose best predictor
  _ae.encodeVertexIndexPredictorIndex(predIndex);
  encodeVertexIndex(
    vertexIndex, predVertexIndices[predIndex], localIndices[predIndex],
    1 + predIndex);
}

void
GeometrySliceBaseEncoder::encodeVertexIndex(
  const int32_t vertexIndex, const int32_t predVertexIndex)
{
  const auto localIndex =
    _traverser->computeLocalIndex(predVertexIndex, vertexIndex);
  encodeVertexIndex(vertexIndex, predVertexIndex, localIndex, 0);
}

void
GeometrySliceBaseEncoder::encodeVertexPosition(const int32_t vertexIndex)
{
  GeometryPredictorSet predSet;
  int32_t shapeIndex = 0;
  int32_t spredIndex = 0;
  const auto predConfig = _predictor->computePredictors(
    vertexIndex, shapeIndex, spredIndex, predSet);
  _predictor->clampPredictors(predSet);
  if (_predictor->shouldUpdatePredictionWeights(predConfig)) {
    const auto predWeightsRes = 
      _predictor->updatePredictionWeights(predConfig);
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      _ae.encodeMultiwayPredictionWeights(predWeightsRes[0]);
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      for (int32_t i = 0; i < 2; ++i) {
        _ae.encodeSinglewayPredictionWeights(predWeightsRes[i]);
      }
    }
  }
  const auto& directBits = _meshpartCtx.directBits();
  const auto& positions = _meshpartCtx.positions();
  const auto& position = positions[vertexIndex];
  const auto& info = _meshpartCtx.geometryMeshpartInfo();
  auto& accurateResidualHistory = _encCtx.accurateResidualHistory;

  // Update predictions by snapping them to the neighborhood surface plane.
  if (predSet.snap) {
    for (int32_t p = 0; p < predSet.count; ++p) {
      _predictor->snapToPlane(
        predSet.snapPlane, position, predSet.preds[p].value());
    }
  }

  const auto ctxIndex = predSet.predInfo
    ? 4 + std::min(2, predSet.predInfo) : int32_t(predConfig);

  // Mark some of the residual components as outliers.
  bool outlierResiduals[3] = {false};
  if (info.predictionSnapToPlane) {
    // This mesh has an irregular surface sampling, and if one of its components
    // is snapped to surface plane, then mark it as an outlier. In this scenario
    // the outlier component is smaller than other components.
    if (predSet.snap) {
      outlierResiduals[predSet.snapPlane.i[2]] = true;
    }
  } else if (predSet.isAccurate && info.prevHighOutlierResidual) {
    // This mesh has regular surface sampling and this vertex has a large
    // prediction neighbohood, likely making this prediction more accurate.
    // If the previous residual is large, then mark this residual as an outlier.
    // In this scenario the outlier components are larger than other components.
    if (accurateResidualHistory.size()) {
      for (int i = 0; i < 3; i++) {
        if (std::abs(accurateResidualHistory.get(0)[i]) >=
            GeometryArithmeticCodingContext::kHighGroupCtxThr) {
          outlierResiduals[i] = true;
        }
      }
    }
  }

  // Compute expected residual value. The expected value is zero in most cases,
  // but for regualarly sampled meshes the more accurate predictors can produce
  // a sequence of residuals with similar values, so previous value is expected.
  GVec expectedResidual = 0;
  if (predSet.isAccurate && info.deltaCodeResidual &&
      accurateResidualHistory.size() >= 3) {
    expectedResidual = computeExpectedValue(accurateResidualHistory, 3);
  }

  GVec residual;
  int32_t predIndex = 0;
  auto positionBits = std::numeric_limits<int32_t>::max();
  // choose predictor leading to the lowest bitrate
  if (predSet.count > 1 || _meshpartCtx.hasDeduplicatedValues()) {
    for (int32_t p = 0; p < predSet.count; ++p) {
      const auto& pred = predSet.preds[p];
      const bool residualIsPosition =
        _predictor->computeResidual(position, pred, residual);

      auto bits = predSet.count > 1
        ? _ae.estimatePredictorIndexBits(p, ctxIndex, shapeIndex)
        : 0;
      if (residualIsPosition) {
        bits += _ae.estimatePositionBits(residual, directBits);
      } else {
        bits += _ae.estimateResidualBits(
          residual - expectedResidual, ctxIndex, outlierResiduals);
      }
      if (bits < positionBits) {
        positionBits = bits;
        predIndex = p;
      }
    }
  }
  _predictor->updatePredictionCosts(
    vertexIndex, predConfig, spredIndex, predIndex);
  if (predSet.predInfo == 3) {
    // Make sure attribute prediction will remain unaffected.
    _meshpartCtx.vertexPredInfo(vertexIndex) = 0;
  }

  const auto& vmap = _reordering.vertexMap();
  const auto vertexCounter = vmap[vertexIndex];
  const auto& uniquePositionMap = _encCtx.uniquePositionMap;
  const auto uniquePosIndex =
    _meshpartCtx.hasDeduplicatedValues() ? uniquePositionMap[vertexIndex] : -1;
  auto& duplicatedPositionMap = _encCtx.duplicatedPositionMap;
  auto& lastDeltaIndex = _encCtx.lastDeltaIndex;
  auto isNewPosition = true;
  int32_t indexDelta;
  if (_meshpartCtx.hasDeduplicatedValues()) {
    const auto lastDuplicatedPosIndex = 
      duplicatedPositionMap[uniquePosIndex];
    if (lastDuplicatedPosIndex >= 0) {
      indexDelta = vertexCounter - 1 - lastDuplicatedPosIndex;
      const auto deltaIndexBits =
        _ae.estimateOldPositionDeltaIndexBits(indexDelta - lastDeltaIndex);
      isNewPosition = positionBits + _ae.estimateIsNewPosition(true)
        < deltaIndexBits + _ae.estimateIsNewPosition(false);
    }
    _ae.encodeIsNewPosition(isNewPosition);
  }

  if (isNewPosition || _encCtx.sliceInfo.repeatedConnectedComponents) {
    if (predSet.count > 1) {
      _ae.encodePredictorIndex(predIndex, ctxIndex, shapeIndex);
    }
  } else {
    // Make sure it's same as the decoder
    predIndex = 0;
  }

  // NB: decoders clamp the reconstructed position.  This encoder doesn't
  // generate values that would be clamped.
  auto& pred = predSet.preds[predIndex];
  const bool residualIsPosition =
    _predictor->computeResidual(position, pred, residual);
  if (isNewPosition) {
    if (residualIsPosition) {
      _ae.encodePosition(residual, directBits);
    } else {
      _ae.encodeResidual(
        residual - expectedResidual, ctxIndex, outlierResiduals);
    }
    if (_meshpartCtx.hasDeduplicatedValues()) {
      duplicatedPositionMap[uniquePosIndex] = vertexCounter;
    }
  } else {
    // This branch can be executed only when _meshpartCtx.hasDeduplicatedValues() is true
    _ae.encodeOldPositionDeltaIndex(indexDelta - lastDeltaIndex);
    lastDeltaIndex = indexDelta;
    duplicatedPositionMap[uniquePosIndex] = vertexCounter;
  }
  if (predSet.isAccurate) {
    accurateResidualHistory.push(residual);
  }
#if PMC_CODEC_DUMP_STATS
  ++_freqs[int32_t(predConfig)][shapeIndex][predIndex];
#endif  // PMC_CODEC_DUMP_STATS

  if (1) {
    _log << "vertex " << vertexCounter << '\n';
    _log << "vertexCounter " << _encCtx.vertexCounter << '\n';
    _log << "\t pos = " << position << '\n';
    _log << "\t res = " << residual << '\n';
    if (pred)
      _log << "\t pred = " << *pred << '\n';
    _log << "\t predIndex = " << predIndex << '\n';
    _log << "\t isNewPosition = " << isNewPosition << '\n';
    auto p0 = _meshpartCtx.vertexPredictionNeighborhood0(vertexIndex);
    auto p1 = _meshpartCtx.vertexPredictionNeighborhood1(vertexIndex);
    auto p2 = _meshpartCtx.vertexPredictionNeighborhood2(vertexIndex);
    for (int k = 0; k < 3; ++k) {
      p0[k] = p0[k] == -1 ? -1 : vmap[p0[k]];
      p1[k] = p1[k] == -1 ? -1 : vmap[p1[k]];
      p2[k] = p2[k] == -1 ? -1 : vmap[p2[k]];
    }
    _log << "\t pred0 = " << p0 << '\n';
    _log << "\t pred1 = " << p1 << '\n';
    _log << "\t pred2 = " << p2 << '\n';
    _log << "\t ctxIndex = " << ctxIndex << '\n';
    _log << "\t shapeIndex = " << shapeIndex << '\n';
    _log.flush();
  }

  if (_encCtx.sliceInfo.repeatedConnectedComponents) {
    auto prevResidual = residual;
    auto& transRefiUpdateCount = _predictor->transRefiUpdateCount;
    auto& transRefiUpdateCounter = _predictor->transRefiUpdateCounter;
    auto& predRefiMode = _predictor->predRefiMode;
    for (int32_t c = 1; c < _encCtx.sliceInfo.ccCount; ++c) {
      const auto vIndex = _stats.vertexIndexInRepeatedCC(
        vertexIndex, _encCtx.sliceCounter, c);
      _predictor->computePredictors(
        vIndex, shapeIndex, spredIndex, predSet, predIndex, c);
      _predictor->clampPrediction(pred);
      const bool residualIsPosition =
        _predictor->computeResidual(positions[vIndex], pred, residual);

      if (residualIsPosition) {
        _ae.encodePosition(residual, directBits);
      } else {
        if (transRefiUpdateCounter < transRefiUpdateCount) {
          _predictor->updateTranslationRefinementCost(
            residual - prevResidual, c);
        } else if (transRefiUpdateCounter == transRefiUpdateCount) {
          _predictor->setPredictionRefinementMode(c);
          _ae.encodePredictionRefinementMode(predRefiMode[c]);
        }

        if (_predictor->shouldUsePredictionRefinement(prevResidual)) {
          if (predRefiMode[c]) {
            _ae.encodeResidual(residual - prevResidual, ctxIndex);
          } else {
            _ae.encodeResidualOfRotationRefinement(
              pred.value(), residual, prevResidual, ctxIndex);
          }
        } else {
          _ae.encodeResidual(residual, ctxIndex);
        }
      }
      if (predSet.predInfo == 3) {
        // Make sure attribute prediction will remain unaffected.
        _meshpartCtx.vertexPredInfo(vIndex) = 0;
      }
      prevResidual = residual;
    }
    ++transRefiUpdateCounter;
  }
}

void 
GeometrySliceBaseEncoder::addToPredictorsCache(const int32_t vertexIndex)
{
  _predictor->addToPredictorsCache(vertexIndex);
}

void
GeometrySliceBaseEncoder::addFace(const int32_t faceIndex)
{
  auto& faceCounter = _encCtx.faceCounter;
  auto& fmap = _reordering.faceMap();
  auto& ifmap = _reordering.inverseFaceMap();
  ifmap[faceCounter] = faceIndex;
  fmap[faceIndex] = faceCounter++;
  assert(faceCounter <= _meshpartCtx.codedFaceCount());
}

bool
GeometrySliceBaseEncoder::addVertex(const int32_t vertexIndex)
{
  auto& vmap = _reordering.vertexMap();
  if (vmap[vertexIndex] == STATE_UNPROCESSED) {
    auto& ivmap = _reordering.inverseVertexMap();
    auto& vertexCounter = _encCtx.vertexCounter;
    _traverser->addVertexToActiveList(vertexCounter);
    vmap[vertexIndex] = vertexCounter;
    ivmap[vertexCounter++] = vertexIndex;
    assert(vertexCounter <= _meshpartCtx.codedVertexCount());
    return true;
  }
  return false;
}

void
GeometrySliceBaseEncoder::computeRepeatedCCpredictors()
{
  if (!_encCtx.sliceInfo.repeatedConnectedComponents) {
    return;
  }

  const auto ffanVertexCount = int32_t(_encCtx.ffanVertices.size());
  for (int32_t i = 0; i < ffanVertexCount; ++i) {
    if (!_encCtx.ffanVertexStates[i]) {
      continue;
    }
    const auto vertexIndex = _encCtx.ffanVertices[i];
    const auto& pred0 = _meshpartCtx.vertexPredictionNeighborhood0(vertexIndex);
    const auto& pred1 = _meshpartCtx.vertexPredictionNeighborhood1(vertexIndex);
    const auto& pred2 = _meshpartCtx.vertexPredictionNeighborhood2(vertexIndex);
    for (int32_t c = 1; c < _encCtx.sliceInfo.ccCount; ++c) {
      const auto vIndex = _stats.vertexIndexInRepeatedCC(
        vertexIndex, _encCtx.sliceCounter, c);
      auto& p0 = _meshpartCtx.vertexPredictionNeighborhood0(vIndex);
      auto& p1 = _meshpartCtx.vertexPredictionNeighborhood1(vIndex);
      auto& p2 = _meshpartCtx.vertexPredictionNeighborhood2(vIndex);
      for (int32_t k = 0; k < 3; ++k) {
        if (pred0[k] >= 0) {
          p0[k] = _stats.vertexIndexInRepeatedCC(
            pred0[k], _encCtx.sliceCounter, c);
        }
        if (pred1[k] >= 0) {
          p1[k] = _stats.vertexIndexInRepeatedCC(
            pred1[k], _encCtx.sliceCounter, c);
        }
        if (pred2[k] >= 0) {
          p2[k] = _stats.vertexIndexInRepeatedCC(
            pred2[k], _encCtx.sliceCounter, c);
        }
      }
    }
  }
}

Error
GeometrySliceBaseEncoder::fillRepeatedCCreordering()
{
  if (!_encCtx.sliceInfo.repeatedConnectedComponents) {
    return Error::OK;
  }

  // Fill vmap and ivmap.
  auto& vmap = _reordering.vertexMap();
  auto& ivmap = _reordering.inverseVertexMap();
  const auto firstRepeatedCCindex = 
    _stats.repeatedCCindices[_encCtx.sliceCounter].front();
  const auto ccVertexCount = 
    _stats.connectedComponentsInfo[firstRepeatedCCindex].vertexCount;
  const auto vCounter0start = _encCtx.sliceInitVertices.back();
  const auto vCounter0end = vCounter0start + ccVertexCount;
  const auto ccCount = _encCtx.sliceInfo.ccCount;
  for (int32_t c = 1; c < ccCount; ++c) {
    const auto offset = c * ccVertexCount;
    for (int32_t vCounter0 = vCounter0start; 
         vCounter0 < vCounter0end; ++vCounter0) {
      const auto vCounter = vCounter0 + offset;
      const auto vIndex0 = ivmap[vCounter0];
      const auto vIndex = _stats.vertexIndexInRepeatedCC(
        vIndex0, _encCtx.sliceCounter, c);
      vmap[vIndex] = vCounter;
      ivmap[vCounter] = vIndex;
    }
  }
  assert(_encCtx.vertexCounter == vCounter0start + ccVertexCount);
  _encCtx.vertexCounter = vCounter0start + ccCount * ccVertexCount;

  // Fill fmap, ifmap and frot.
  auto& fmap = _reordering.faceMap();
  auto& ifmap = _reordering.inverseFaceMap();
  auto& frot = _reordering.faceIndicesRotations();
  auto& indices = _meshpartCtx.indices();
  const auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  const auto ccFaceCount = 
    _stats.connectedComponentsInfo[firstRepeatedCCindex].faceCount;
  const auto fCounter0start = _encCtx.sliceInitFaces.back();
  const auto fCounter0end = fCounter0start + ccFaceCount;
  for (int32_t c = 1; c < ccCount; ++c) {
    const auto faceOffset = c * ccFaceCount;
    for (int32_t fCounter0 = fCounter0start; 
         fCounter0 < fCounter0end; ++fCounter0) {
      const auto fCounter = fCounter0 + faceOffset;
      const auto fIndex0 = ifmap[fCounter0];
      const auto fIndex =
        _stats.faceIndexInRepeatedCC(fIndex0, _encCtx.sliceCounter, c);
      fmap[fIndex] = fCounter;
      ifmap[fCounter] = fIndex;

      const auto rot = frot[fIndex0];
      frot[fIndex] = rot;
      if (rot) {
        const auto k0 = facesStartIndices[fIndex];
        const auto k1 = facesStartIndices[fIndex + 1];
        const auto it0 = indices.begin() + k0;
        const auto it1 = indices.begin() + k1;
        std::rotate(it0, it0 + rot, it1);
      }
    }
  }
  assert(_encCtx.faceCounter == fCounter0start + ccFaceCount);
  _encCtx.faceCounter = fCounter0start + ccCount * ccFaceCount;

  return Error::OK;
}

}  // namespace pmc
