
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

#include <lib/private/geometry/pmGeometrySliceDecoder.hpp>

#include <iterator>

namespace pmc {

Error
GeometrySliceBaseDecoder::initLog()
{
  const auto& meshpartInfo = _meshpartCtx.geometryMeshpartInfo();

  if (_log.is_open()) {
    _log.close();
  }

  _log.open(toLogFileName(
    "gdec_", meshpartInfo.frameOrderCount, 
    meshpartInfo.meshpartId, _decCtx.sliceCounter));

  return Error::OK;
}

Error
GeometrySliceBaseDecoder::init()
{
  // Initializations used for both polygon-fan 
  // and dual-degree decoders can be put here.
  _decCtx.lastDeltaIndex = 0;
  
  const auto predictionStrategy =
    PredictionStrategy(_gsh.gsh_prediction_strategy);
  switch (predictionStrategy) {
    case PredictionStrategy::LINEAR:
      _predictor = std::make_unique<GeometryLinearPredictor>(_meshpartCtx);
      break;

    default: return Error::GEOMETRY_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  }
  
  const auto ccCount = 
    _decCtx.sliceInfo.repeatedConnectedComponents
    ? _decCtx.sliceInfo.ccCount : 1;

  return _predictor->init(
    _gsh.gsh_singleway_prediction_log2_update_period,
    _gsh.gsh_multiway_prediction_log2_update_period,
    0,
    0,
    _gsh.gsh_singleway_prediction_initial_weights_present,
    _gsh.gsh_singleway_prediction_initial_weights,
    _gsh.gsh_multiway_prediction_initial_weights_present,
    _gsh.gsh_multiway_prediction_initial_weights,
    _gsh.gsh_prediction_refinement_log2_threshold,
    0,
    _gsh.gsh_translation_refinement_cost_log2_update_count,
    ccCount);
}

Error
GeometrySliceBaseDecoder::parseSliceHeader(
  const ByteBuffer& ibuffer,
  const GeometryContext& meshpartCtx,
  const SequenceParameterSet& sps,
  const GeometryIntraMeshpartHeader& gmph,
  GeometryIntraSliceHeader& gsh,
  GeometryDecodingContext& decCtx,
  size_t& headerByteCount)
{
  auto err = HighLevelSyntaxReader::parseGeometrySliceHeader(
    ibuffer, sps, gmph, gsh, headerByteCount);
  if (err != Error::OK)
    return err;

  const auto& meshpartInfo = meshpartCtx.geometryMeshpartInfo();
  auto& sliceInfo = decCtx.sliceInfo;
  sliceInfo.meshpartId = gmph.gmph_meshpart_id;

  if (gmph.gmph_num_slices_minus1) {
    if (gmph.gmph_face_type < 2) {
      gsh.gsh_face_type = gmph.gmph_face_type;
    }
    sliceInfo.vertexCount = gsh.gsh_num_vertices_minus1 + 1;
    sliceInfo.faceCount = gsh.gsh_num_faces;
    const auto minFaceDegree = gsh.gsh_face_type == 1 ? 4 : 3;
    sliceInfo.indexCount =
      gsh.gsh_num_indices_delta + minFaceDegree * sliceInfo.faceCount;
  } else {
    gsh.gsh_face_type = gmph.gmph_face_type;
    sliceInfo.vertexCount = meshpartInfo.codedVertexCount;
    sliceInfo.faceCount = meshpartInfo.codedFaceCount;
    sliceInfo.indexCount = meshpartInfo.codedIndexCount;
  }
  sliceInfo.faceType = MeshFaceType(gsh.gsh_face_type);

  if (!gsh.gsh_prediction_info_present_flag) {
    gsh.gsh_prediction_strategy = gmph.gmph_prediction_strategy;
    gsh.gsh_singleway_prediction_log2_update_period =
      gmph.gmph_singleway_prediction_log2_update_period;
    gsh.gsh_singleway_prediction_initial_weights_present =
      gmph.gmph_singleway_prediction_initial_weights_present;
    if (gsh.gsh_singleway_prediction_initial_weights_present) {
      for (int32_t k = 0; k < 2; ++k) {
        gsh.gsh_singleway_prediction_initial_weights[k] =
          gmph.gmph_singleway_prediction_initial_weights[k];
      }
    }
    gsh.gsh_multiway_prediction_log2_update_period =
      gmph.gmph_multiway_prediction_log2_update_period;
    gsh.gsh_multiway_prediction_initial_weights_present =
      gmph.gmph_multiway_prediction_initial_weights_present;
    if (gsh.gsh_multiway_prediction_initial_weights_present) {
      for (int32_t k = 0; k < 2; ++k) {
        gsh.gsh_multiway_prediction_initial_weights[k] =
          gmph.gmph_multiway_prediction_initial_weights[k];
      }
    }
  }

  if (!gsh.gsh_binarization_info_present_flag) {
    gsh.gsh_group_context_mode = gmph.gmph_group_context_mode;
    gsh.gsh_flip_sign_mode = gmph.gmph_flip_sign_mode;
  }

  sliceInfo.connectivityRegularized =
    gmph.gmph_connectivity_regularized && gmph.gmph_num_slices_minus1
    ? gsh.gsh_connectivity_regularized : gmph.gmph_connectivity_regularized;

  if (!inRange(gsh.gsh_num_repeated_connected_components, 0, MaxGeometryMeshpartFaceCount))
    return Error::BITSTREAM_CONSTRAINT;

  if (!gsh.gsh_num_repeated_connected_components)
    sliceInfo.repeatedConnectedComponents = false;
  else {
    sliceInfo.repeatedConnectedComponents = true;
    sliceInfo.ccCount = gsh.gsh_num_repeated_connected_components + 1;
    decCtx.sliceCCcounts.push_back(sliceInfo.ccCount);
    decCtx.repeatedCCvertexCount = sliceInfo.vertexCount / sliceInfo.ccCount;
  }

  sliceInfo.quadDominated = gsh.gsh_quad_dominated;

  decCtx.sliceInitVertices.push_back(decCtx.vertexCounter);
  decCtx.sliceInitFaces.push_back(decCtx.faceCounter);
  decCtx.sliceInitIndices.push_back(decCtx.indexCounter);

  return Error::OK;
}

Error 
GeometrySliceBaseDecoder::decode(ByteBuffer& payloadBuffer)
{
  _status = initLog();
  if (_status != Error::OK) {
    return _status;
  }

  _status = init();
  if (_status != Error::OK) {
    return _status;
  }

  _status = _ad.start(
    payloadBuffer, _meshpartCtx, _decCtx.sliceInfo,
    _gsh.gsh_group_context_mode, _gsh.gsh_flip_sign_mode);
  if (_status != Error::OK) {
    return _status;
  }

  _status = decodeSlice();
  if (_status != Error::OK) {
    return _status;
  }

  payloadBuffer.size += _ad.stop(payloadBuffer);

  _status = fillRepeatedCCfaceIndices();

  return _status;
}

int32_t
GeometrySliceBaseDecoder::decodeFaceDegree()
{
  switch (_decCtx.sliceInfo.faceType) {
    case MeshFaceType::TRIANGULAR:
      return 3;
    
    case MeshFaceType::QUADRILATERAL:
      return 4;
    
    case MeshFaceType::TRIANGULAR_QUADRILATERAL:
      return 3 + _ad.decodeIsQuadFace();
    
    case MeshFaceType::POLYGONAL:
      return _ad.decodeFaceDegree();
    
    default: return 0;
  }
}

int32_t
GeometrySliceBaseDecoder::decodeVertexIndex(
  const int32_t predVertexIndex, const int32_t ctxIndex)
{
  const auto localIndex = _ad.decodeVertexLocalIndex(ctxIndex);
  const auto direction = localIndex == 0 && !_traverser->state(predVertexIndex)
    ? _ad.decodeVertexIndexDirection()
    : localIndex < 0;
  const auto vertexIndex =
    _traverser->computeGlobalIndex(predVertexIndex, localIndex, direction);

  _log << "\t vindex start=" << predVertexIndex << " -> target=" << vertexIndex
       << " i=" << localIndex << " d=" << direction << '\n';

  return vertexIndex;
}

int32_t
GeometrySliceBaseDecoder::decodeVertexIndex(const int32_t (&predVertexIndices)[2])
{
  const auto predIndex = _ad.decodeVertexIndexPredictorIndex();
  return decodeVertexIndex(predVertexIndices[predIndex], predIndex + 1);
}

void
GeometrySliceBaseDecoder::decodeVertexPosition(const int32_t vertexIndex)
{
  GeometryPredictorSet predSet;
  int32_t shapeIndex = 0;
  int32_t spredIndex = 0;
  const auto predConfig = _predictor->computePredictors(
    vertexIndex, shapeIndex, spredIndex, predSet);
  _predictor->clampPredictors(predSet);
  if (_predictor->shouldUpdatePredictionWeights(predConfig)) {
    std::array<GVec, 2> predWeightsRes;
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      predWeightsRes[0] = _ad.decodeMultiwayPredictionWeights();
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      for (int32_t i = 0; i < 2; ++i) {
        predWeightsRes[i] = _ad.decodeSinglewayPredictionWeights();
      }
    }
    _predictor->updatePredictionWeights(predConfig, predWeightsRes);
  }
  const auto ctxIndex = predSet.predInfo
    ? 4 + std::min(2, predSet.predInfo) : int32_t(predConfig);
  if (predSet.predInfo == 3) {
    _meshpartCtx.vertexPredInfo(vertexIndex) = 0;
  }
  const auto& info = _meshpartCtx.geometryMeshpartInfo();
  auto& accurateResidualHistory = _decCtx.accurateResidualHistory;

  // Mark some of the residual components as outliers.
  bool outlierResiduals[3] {false};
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

  int32_t predIndex = 0;
  const auto isNewPosition = _meshpartCtx.hasDeduplicatedValues()
    ? _ad.decodeIsNewPosition() : true;
  if (isNewPosition || _decCtx.sliceInfo.repeatedConnectedComponents) {
    if (predSet.count > 1) {
      predIndex = _ad.decodePredictorIndex(ctxIndex, shapeIndex);
    }
    assert(predIndex >= 0 && predIndex < 4);
  }
  auto& pred = predSet.preds[predIndex];

  auto& position = _meshpartCtx.position(vertexIndex);
  GVec residual;
  const int32_t snapCoord = predSet.snap ? predSet.snapPlane.i[2] : -1;
  if (isNewPosition) {
    residual = !pred.has_value()
      ? _ad.decodePosition(_meshpartCtx.directBits())
      : _ad.decodeResidual(ctxIndex, outlierResiduals) + expectedResidual;
    _predictor->computePosition(pred, residual, position);
    if (predSet.snap) {
      _predictor->snapToPlane(predSet.snapPlane, position, pred.value());
      position[snapCoord] = pred.value()[snapCoord] + residual[snapCoord];
    }
  } else {
    auto& lastDeltaIndex = _decCtx.lastDeltaIndex;
    const auto indexDelta = _ad.decodeOldPositionDeltaIndex() + lastDeltaIndex;
    const auto vindex = vertexIndex - indexDelta - 1;
    lastDeltaIndex = indexDelta;

    assert(vindex >= _decCtx.sliceInitVertices.back() && vindex < vertexIndex);
    position = _meshpartCtx.position(vindex);
    _predictor->computeResidual(position, pred, residual);
    if (predSet.snap) {
      _predictor->snapToPlane(predSet.snapPlane, position, pred.value());
      residual[snapCoord] = position[snapCoord] - pred.value()[snapCoord];
    }
  }

  _predictor->clampValue(position);
  if (predSet.isAccurate) {
    accurateResidualHistory.push(residual);
  }

  if (1) {
    _log << "vertex " << vertexIndex << '\n';
    _log << "vertexCounter " << _decCtx.vertexCounter << '\n';
    _log << "\t pos = " << position << '\n';
    _log << "\t res = " << residual << '\n';
    if (pred)
      _log << "\t pred = " << *pred << '\n';
    _log << "\t predIndex = " << predIndex << '\n';
    _log << "\t isNewPosition = " << isNewPosition << '\n';
    _log << "\t pred0 = " << _meshpartCtx.vertexPredictionNeighborhood0(vertexIndex) << '\n';
    _log << "\t pred1 = " << _meshpartCtx.vertexPredictionNeighborhood1(vertexIndex) << '\n';
    _log << "\t pred2 = " << _meshpartCtx.vertexPredictionNeighborhood2(vertexIndex) << '\n';
    _log << "\t ctxIndex = " << ctxIndex << '\n';
    _log << "\t shapeIndex = " << shapeIndex << '\n';
    _log.flush();
  }

  if (_decCtx.sliceInfo.repeatedConnectedComponents) {
    auto prevResidual = residual;
    auto& transRefiUpdateCount = _predictor->transRefiUpdateCount;
    auto& transRefiUpdateCounter = _predictor->transRefiUpdateCounter;
    auto& predRefiMode = _predictor->predRefiMode;
    for (int32_t c = 1; c < _decCtx.sliceInfo.ccCount; ++c) {
      const auto vIndex = vertexIndex + c * _decCtx.repeatedCCvertexCount;
      _predictor->computePredictors(
        vIndex, shapeIndex, spredIndex, predSet, predIndex, c);
      _predictor->clampPrediction(pred);

      if (!pred.has_value()) {
        residual = _ad.decodePosition(_meshpartCtx.directBits());
      } else {
        if (transRefiUpdateCounter == transRefiUpdateCount) {
          predRefiMode[c] = _ad.decodePredictionRefinementMode();
        }
        if (_predictor->shouldUsePredictionRefinement(prevResidual)) {
          if (predRefiMode[c]) {
            residual = prevResidual + _ad.decodeResidual(ctxIndex);
          } else {
            residual = _ad.decodeResidualOfRotationRefinement(
              pred.value(), prevResidual, ctxIndex);
          }
        } else {
          residual = _ad.decodeResidual(ctxIndex);
        }
      }
      _predictor->computePosition(
        pred, residual, _meshpartCtx.position(vIndex));
      _predictor->clampValue(position);
      if (predSet.predInfo == 3) {
        _meshpartCtx.vertexPredInfo(vIndex) = 0;
      }
      prevResidual = residual;
    }
    ++transRefiUpdateCounter;
  }
}

void 
GeometrySliceBaseDecoder::addToPredictorsCache(const int32_t vertexIndex)
{
  _predictor->addToPredictorsCache(vertexIndex);
}

void 
GeometrySliceBaseDecoder::computeRepeatedCCpredictors()
{
  if (!_decCtx.sliceInfo.repeatedConnectedComponents) {
    return;
  }

  const auto ffanVertexCount = int32_t(_decCtx.ffanVertices.size());
  for (int32_t i = 0; i < ffanVertexCount; ++i) {
    if (!_decCtx.ffanVertexStates[i]) {
      continue;
    }
    const auto vertexIndex = _decCtx.ffanVertices[i];
    const auto& pred0 = _meshpartCtx.vertexPredictionNeighborhood0(vertexIndex);
    const auto& pred1 = _meshpartCtx.vertexPredictionNeighborhood1(vertexIndex);
    const auto& pred2 = _meshpartCtx.vertexPredictionNeighborhood2(vertexIndex);
    for (int32_t c = 1; c < _decCtx.sliceInfo.ccCount; ++c) {
      const auto offset = c * _decCtx.repeatedCCvertexCount;
      const auto vIndex = vertexIndex + offset;
      auto& p0 = _meshpartCtx.vertexPredictionNeighborhood0(vIndex);
      auto& p1 = _meshpartCtx.vertexPredictionNeighborhood1(vIndex);
      auto& p2 = _meshpartCtx.vertexPredictionNeighborhood2(vIndex);
      for (int32_t k = 0; k < 3; ++k) {
        if (pred0[k] >= 0) {
          p0[k] = pred0[k] + offset;
        }
        if (pred1[k] >= 0) {
          p1[k] = pred1[k] + offset;
        }
        if (pred2[k] >= 0) {
          p2[k] = pred2[k] + offset;
        }
      }
    }
  }
}

Error
GeometrySliceBaseDecoder::fillRepeatedCCfaceIndices()
{
  if (!_decCtx.sliceInfo.repeatedConnectedComponents) {
    return Error::OK;
  }
  
  // Fill indices and facesStartIndices.
  auto& indices = _meshpartCtx.indices();
  auto& facesStartIndices = _meshpartCtx.facesStartIndices();
  const auto& sliceInfo = _decCtx.sliceInfo;
  const auto ccCount = sliceInfo.ccCount;
  const auto sliceInitVertex = _decCtx.sliceInitVertices.back();
  const auto sliceInitFace = _decCtx.sliceInitFaces.back();
  const auto sliceInitIndex = _decCtx.sliceInitIndices.back();
  const auto ccIndexCount = _decCtx.indexCounter - sliceInitIndex;
  const auto ccFaceCount = _decCtx.faceCounter - sliceInitFace;
  assert(ccIndexCount == sliceInfo.indexCount / ccCount);
  assert(ccFaceCount == sliceInfo.faceCount / ccCount);
  for (int32_t c = 1; c < ccCount; ++c) {
    const auto vOffset = c * _decCtx.repeatedCCvertexCount;
    const auto iOffset = sliceInitIndex + c * ccIndexCount;
    for (int32_t i = 0; i < ccIndexCount; ++i) {
      indices[iOffset + i] = indices[sliceInitIndex + i] + vOffset;
    }
    const auto cc0faceStartIndex = sliceInitFace + 1;
    const auto fOffset = cc0faceStartIndex + c * ccFaceCount;
    for (int32_t f = 0; f < ccFaceCount; ++f) {
      const auto i = cc0faceStartIndex + f;
      const auto j = fOffset + f;
      facesStartIndices[j] = 
        facesStartIndices[j - 1] + facesStartIndices[i] - facesStartIndices[i - 1];
    }
  }

  _decCtx.vertexCounter = sliceInitVertex + sliceInfo.vertexCount;
  _decCtx.faceCounter = sliceInitFace + sliceInfo.faceCount;
  _decCtx.indexCounter = sliceInitIndex + sliceInfo.indexCount;

  return Error::OK;
}

}  // namespace pmc
