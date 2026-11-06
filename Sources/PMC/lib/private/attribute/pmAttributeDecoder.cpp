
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

#include <lib/private/attribute/pmAttributeDecoder.hpp>
#include <lib/private/geometry/pmGeometryArithmeticCodingContext.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

Error
AttributeDecoder::parseMeshpartInfo(
  const ByteBuffer& ibuffer,
  const SequenceParameterSet& sps,
  const AttributeParameterSet& aps,
  AttributeIntraMeshpartHeader& amph,
  AttributeMeshpartInfo& meshpartInfo,
  size_t& headerByteCount)
{
  headerByteCount = 0;
  auto status = HighLevelSyntaxReader::parseAttributeMeshpartHeader(
    ibuffer, sps, aps, amph, headerByteCount);
  if (status != Error::OK) {
    return status;
  }

  const auto& attributeDescriptions = sps.sps_attribute_descriptions;
  const auto attributeId = amph.amph_attribute_id;
  auto attrDescpIt = std::find_if(
    attributeDescriptions.begin(), attributeDescriptions.end(),
    [attributeId](const AttributeDescription& ad) {
      return ad.ad_attribute_id == attributeId;
    });
  if (attrDescpIt == attributeDescriptions.end()) {
    return Error::ATTRIBUTE_MESHPART_MISSING_ATTRIBUTE_ID_IN_SPS;
  }

  meshpartInfo.attributeId = attributeId;
  meshpartInfo.frameOrderCount = amph.amph_frame_order_hint;
  meshpartInfo.meshpartId = amph.amph_meshpart_id;
  meshpartInfo.vectorCount = amph.amph_num_vectors_minus1 + 1;

  meshpartInfo.componentsPerVector = attrDescpIt->ad_num_components;
  if (meshpartInfo.componentsPerVector > MaxAttributeComponentCount)
    return Error::ATTRIBUTE_COMPONENT_COUNT_OUT_OF_RANGE;

  int minComponents = !attrDescpIt->ad_indices_interpretation;
  if (meshpartInfo.componentsPerVector < minComponents)
    return Error::ATTRIBUTE_COMPONENT_COUNT_OUT_OF_RANGE;

  if (attrDescpIt->coordSys) {
    using AICS = AttributeInfo::CoordinateSystem;
    const auto& adCoordSys = *attrDescpIt->coordSys;
    auto& mpiCoordSys = meshpartInfo.coordSys.emplace(AICS{});
    mpiCoordSys.scale.p = adCoordSys.ratio_m_minus1 + 1;
    mpiCoordSys.scale.q = adCoordSys.ratio_n_minus1 + 1;
    mpiCoordSys.origin = adCoordSys.origin;
    mpiCoordSys.originScaleLog2 = adCoordSys.origin_scale_log2;
  }
  meshpartInfo.coordSysProjection =
    CoordSysProjection(attrDescpIt->ad_coord_sys_proj);

  meshpartInfo.explicitIndices = amph.amph_reconstruct_explicit_indices;
  meshpartInfo.deduplicatedValues = amph.amph_deduplicated_values;
  meshpartInfo.indexCount = amph.amph_num_indices_minus1 + 1;

  meshpartInfo.type = AttributeType(attrDescpIt->ad_type);
  meshpartInfo.scope = AttributeScope(attrDescpIt->ad_scope);
  if (meshpartInfo.scope == AttributeScope::DERIVED)
    meshpartInfo.derivedScope.scopedAttributeId =
      attrDescpIt->derivedScope.ad_scoped_attribute_id;

  meshpartInfo.sparse = amph.amph_sparse;
  meshpartInfo.indicesInterpretation =
    IndicesInterpretation(attrDescpIt->ad_indices_interpretation);

  meshpartInfo.name = attrDescpIt->ad_attribute_name;
  meshpartInfo.jsonCustomAui = attrDescpIt->ad_custom_aui_json;

  meshpartInfo.prevHighOutlierResidual = amph.amph_prev_high_outlier_residual;
  meshpartInfo.sameHighOutlierResidual = amph.amph_same_high_outlier_residual;
  meshpartInfo.deltaCodeResidual = amph.amph_delta_code_residual;
  meshpartInfo.useTexCoordinatesPredictors =
    (PredictionStrategy(amph.amph_prediction_strategy)
     == PredictionStrategy::TEX_COORD_GEOMETRY_GUIDED);

  meshpartInfo.outputVectorCount = amph.amph_output_num_present ? amph.amph_output_num_vectors_minus1 + 1 : meshpartInfo.vectorCount;
  meshpartInfo.outputIndexCount = amph.amph_output_num_present ? amph.amph_output_num_indices_minus1 + 1 : meshpartInfo.indexCount;

  if (!attrDescpIt->ad_num_components)
    meshpartInfo.outputVectorCount = meshpartInfo.vectorCount = 0;

  return Error::OK;
}

Error
AttributeDecoder::initLog(const AttributeMeshpartInfo& info) {
  if (_log.is_open()) {
    _log.close();
  }

  _log.open(toLogFileName(
    "adec_", info.frameOrderCount, info.attributeId, info.meshpartId));

  return Error::OK;
}

Error
AttributeDecoder::decode(
  const ByteBuffer& ibuffer,
  const SequenceParameterSet& sps,
  const AttributeParameterSet& aps,
  const GeometryContext& geomCtx,
  AttributeMeshpart& attributeMeshpart)
{
  auto &info = attributeMeshpart.info;
  size_t headerByteCount = 0;
  _status = parseMeshpartInfo(
    ibuffer, sps, aps, _amph, info, headerByteCount);
  if (_status != Error::OK) {
    return _status;
  }

  _status = initLog(info);
  if (_status != Error::OK) {
    return _status;
  }

  const ByteBuffer payloadBuffer {
    ibuffer.capacity - headerByteCount, 0, ibuffer.data + headerByteCount};
  _status = checkAttributeMeshpart(attributeMeshpart);
  if (_status != Error::OK) {
    return _status;
  }

  // initialization
  _status = init(attributeMeshpart, geomCtx);
  if (_status != Error::OK) {
    return _status;
  }

  const bool octahedralPred =
    PredictionStrategy(_amph.amph_prediction_strategy) ==
      PredictionStrategy::UNITARY_OCTAHEDRAL_NORMAL_VECTOR;

  const int numCodedComponents = octahedralPred ? 2 : info.componentsPerVector;

  // Whether some components of the residual may be marked as outliers and
  // decoded from a separate context.
  const bool hasOutlierResidualComponent =
    info.prevHighOutlierResidual || info.sameHighOutlierResidual;

  int32_t restrictedOutlierResidualComponent = -2;
  if (_ctx->attributeMeshpartInfo().sameHighOutlierResidual) {
    restrictedOutlierResidualComponent = -1;
    if (!_amph.amph_same_high_outlier_last_comp_eligible)
      restrictedOutlierResidualComponent = numCodedComponents - 1;
  }

  // start arithmetic decoder
  _status = _ad.start(
    numCodedComponents, payloadBuffer, hasOutlierResidualComponent,
    restrictedOutlierResidualComponent);
  if (_status != Error::OK) {
    return _status;
  }

  // decode meshpart
  _status = decodeMeshpart(geomCtx);
  if (_status != Error::OK) {
    return _status;
  }

  // Special case: clear origin that has already been applied during decoding
  using PS = PredictionStrategy;
  if (PS(_amph.amph_prediction_strategy) == PS::UNITARY_NORMAL_VECTOR)
    _ctx->attributeOrigin({});

  return fillMeshpartBuffers(attributeMeshpart.buffers);
}

Error
AttributeDecoder::init(
  const AttributeMeshpart& attributeMeshpart, 
  const GeometryContext& geomCtx)
{
  // initialize attribute context
  const auto& info = attributeMeshpart.info;
  const auto componentsPerVector = info.componentsPerVector;
  AVec ampOrigin;
  AVec ampMaxVal;
  for (int32_t k = 0; k < componentsPerVector; ++k) {
    ampMaxVal[k] = _amph.amph_value_max[k];
    ampOrigin[k] = _amph.amph_origin[k];
  }

  _ctx->setCoordSystem(info, ampOrigin, ampMaxVal);
  auto status = _ctx->init(info, geomCtx);
  if (status != Error::OK) {
    return status;
  }

  status = _predictor->init(
    _amph.amph_singleway_prediction_log2_update_period,
    _amph.amph_multiway_prediction_log2_update_period,
    0,
    0,
    _amph.amph_singleway_prediction_initial_weights_present,
    _amph.amph_singleway_prediction_initial_weights,
    _amph.amph_multiway_prediction_initial_weights_present,
    _amph.amph_multiway_prediction_initial_weights);
  if (status != Error::OK) {
    return status;
  }

  // initialize traverser
  status = createTraverser();
  if (status != Error::OK)
    return status;

  if (_traverser) {
    status = _traverser->init(_ctx->vectorCount(), _ctx->componentsPerVector());
    if (status != Error::OK) {
      return status;
    }
  }
  return status;
}

Error
AttributeDecoder::createTraverser()
{
  switch (TraversalStrategy(_amph.amph_traversal_strategy)) {
  case TraversalStrategy::CONNECTIVITY_GUIDED:
    _traverser = std::make_unique<AttributeConnectivityGuidedTraverser>();
    return Error::OK;

  case TraversalStrategy::GEOMETRY_GUIDED:
    _traverser = std::make_unique<AttributeGeometryGuidedTraverser>();
    return Error::OK;

  case TraversalStrategy::GEOMETRY_DEFINED:
    _traverser.reset(nullptr);
    return Error::OK;

  default:
    return Error::ATTRIBUTE_MESHPART_TRAVERSAL_MODE_NOT_SUPPORTED;
  }
}

Error
AttributeDecoder::decodeAttributeValues()
{
  for (int firstComponent = 0; firstComponent < _ctx->componentsPerVector();
       firstComponent += MaxAttributeCodedComponentCount) {
    const int componentCount = std::min(
      _ctx->componentsPerVector() - firstComponent,
      MaxAttributeCodedComponentCount);
    auto ret = _predictor->start(firstComponent, componentCount);
    if (ret != Error::OK) {
      return ret;
    }

    ret = _ad.startSubVec(firstComponent, componentCount);
    if (ret != Error::OK) {
      return ret;
    }

    ret = _ctx->initState();
    if (ret != Error::OK) {
      return ret;
    }

    _log << "attribute values\n";
    ret = _traverser ? decodeAttributeValuesWithTraverser()
                     : decodeAttributeValuesWithoutTraverser();
    if (ret != Error::OK) {
      return ret;
    }
  }

  return Error::OK;
}

Error
AttributeDecoder::decodeAttributeValuesWithoutTraverser()
{
  const auto attributeCount = _ctx->vectorCount();
  auto& status = _ctx->status();
  for (int32_t attrIndex = 0; attrIndex < attributeCount; ++attrIndex) {
    decodeAttribute(attrIndex);
    status[attrIndex] = true;
  }
  return Error::OK;
}

Error
AttributeDecoder::decodeAttributeValuesWithTraverser()
{
  const auto& vindices = _ctx->geometeryIndices();
  const auto& positions = _ctx->positions();
  const auto& cornerTable = _ctx->cornerTable();
  const auto attributeCount = _ctx->vectorCount();
  const auto& facesStartIndices = _ctx->facesStartIndices();
  const auto& attributeCornerTableIndices = _ctx->attributeCornerTableIndices();
  auto& status = _ctx->status();
  std::vector<int32_t> faceStates(
    _ctx->faceCount(), STATE_UNPROCESSED);
  std::vector<int32_t> newAttributeIndices;
  int32_t attributeCounter = 0;
  const auto& adjacentCorners = cornerTable.adjacentCorners();
  for (int32_t attrIndex = 0; attributeCounter < attributeCount; ++attrIndex) {
    if (!status[attrIndex]) {
      ++attributeCounter;
      decodeAttribute(attrIndex);
      status[attrIndex] = true;
      _traverser->insertAttributeInPriorityQueue(attrIndex);

      while (!_traverser->isPriorityQueueEmpty()
             && attributeCounter < attributeCount) {
        const auto pivotAttrIndex = _traverser->nextPivot();
        const auto neighborCount =
          cornerTable.adjacentCornerCount(pivotAttrIndex);

        _log << "\t pivot " << pivotAttrIndex << " [" << neighborCount
             << "]\n";

        int32_t remainingNeighborCounter = neighborCount;
        const auto nstart =
          cornerTable.adjacentCornersStartIndex(pivotAttrIndex);
        const auto nend = cornerTable.adjacentCornersEndIndex(pivotAttrIndex);
        newAttributeIndices.resize(0);
        for (int32_t n = nstart; n < nend && remainingNeighborCounter > 0;
             ++n) {
          const auto cornerIndex0 = adjacentCorners[n];

          _log << "\t startCorner " << cornerIndex0 << '\n';

          if (
            faceStates[cornerTable.faceIndex(cornerIndex0)]
            != STATE_UNPROCESSED) {
            continue;
          }
          // find left most neighbor
          auto cornerIndex = cornerIndex0;
          for (int32_t i = 0; i < remainingNeighborCounter; ++i) {
            const auto nextCornerIndex = cornerTable.swingLeft(cornerIndex);
            if (
              nextCornerIndex < 0 || nextCornerIndex == cornerIndex0
              || faceStates[cornerTable.faceIndex(nextCornerIndex)]
                != STATE_UNPROCESSED) {
              break;
            }
            cornerIndex = nextCornerIndex;

            _log << "\t\t nextCorner " << cornerIndex << '\n';
          }

          _log << "\t\t finalCorner " << cornerIndex << '\n';
          _log << "\t Neighbors\n";

          int32_t lastFaceIndex = -1;
          int32_t lastVertexIndex = -1;
          int32_t lastAttrIndex = -1;
          while (cornerIndex >= 0) {
            const int32_t faceIndex = cornerTable.faceIndex(cornerIndex);

            if (faceStates[faceIndex] != STATE_UNPROCESSED) {
              if (faceIndex != lastFaceIndex) {
                // We reached a new processed face. Terminate the loop.
                break;
              }
            } else {
              faceStates[faceIndex] = STATE_PROCESSED;
              const int32_t startIndex = facesStartIndices[faceIndex];

              const int32_t pivotIndex = cornerTable.index(cornerIndex);
              const int32_t pivotOffset = pivotIndex - startIndex;
              const int32_t faceDegree = cornerTable.faceDegree(cornerIndex);
              for (int32_t fanOffset = faceDegree - 1; fanOffset > 0;
                   --fanOffset) {
                const int32_t localIndex =
                  startIndex + ((pivotOffset + fanOffset) % faceDegree);
                const int32_t currAttrIndex =
                  attributeCornerTableIndices[localIndex];
                const int32_t currVertexIndex = vindices[localIndex];
                if (
                  std::find(
                    newAttributeIndices.begin(), newAttributeIndices.end(),
                    currAttrIndex)
                  == newAttributeIndices.end()) {
                  newAttributeIndices.push_back(currAttrIndex);
                }
                if (
                  lastAttrIndex != -1 && pivotAttrIndex != lastAttrIndex
                  && pivotAttrIndex != currAttrIndex
                  && lastAttrIndex != currAttrIndex) {
                  const auto pivotVertexIndex =
                    vindices[cornerTable.index(cornerIndex)];

                  _traverser->updatePriorities(
                    lastAttrIndex, currAttrIndex, pivotVertexIndex,
                    lastVertexIndex, currVertexIndex, positions);
                }
                lastVertexIndex = currVertexIndex;
                lastAttrIndex = currAttrIndex;
              }
            }
            lastFaceIndex = faceIndex;

            --remainingNeighborCounter;
            cornerIndex = cornerTable.swingRight(cornerIndex);
          }
        }

        _log << "\t newAttributes\n";
        for (const auto newAttrIndex : newAttributeIndices) {
          _log << "\t\t " << newAttrIndex << '\n';

          if (status[newAttrIndex]) {
            _traverser->updateAttributeInPriorityQueue(newAttrIndex);
          } else {
            ++attributeCounter;
            decodeAttribute(newAttrIndex);
            status[newAttrIndex] = true;
            _traverser->insertAttributeInPriorityQueue(newAttrIndex);
          }
        }
      }
    }
  }
  return Error::OK;
}

Error
AttributeDecoder::decodeAttribute(const int32_t attrIndex)
{
  const auto activeComponentsPerVector =
    _predictor->activeComponentsPerVector();
  assert(activeComponentsPerVector <= ASubVec().size());
  auto& attributes = _ctx->attributes();
  const auto& info = _ctx->attributeMeshpartInfo();
  auto& accurateResidualHistory = _ctx->accurateResidualHistory();
  AttributePredictorSet predSet;
  ASubVec residual(0);
  const auto predConfig = _predictor->computePredictors(attrIndex, predSet);
  for (int32_t p = 0; p < predSet.count; ++p) {
    _predictor->clampPrediction(predSet.preds[p]);
  }

  if (_predictor->shouldUpdatePredictionWeights(predConfig)) {
    GVec predWeightsRes;
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      predWeightsRes = _ad.decodeMultiwayPredictionWeights();
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      predWeightsRes = _ad.decodeSinglewayPredictionWeights();
    }
    _predictor->updatePredictionWeights(predWeightsRes, predConfig);
  }
  int32_t ctxIndex;
  if (predSet.predInfo) {
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      ctxIndex = 4 + predSet.predInfo;
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      ctxIndex = 7;
    } else {
      assert(false);
    }
  } else {
    ctxIndex = int32_t(predConfig);
  }

  // Mark some of the residual components as outliers.
  ASubVecT<bool> outliers {false};
  if (predSet.isAccurate && info.prevHighOutlierResidual) {
    // This mesh has regular surface sampling and this attribute has a large
    // prediction neighbohood, likely making this prediction more accurate.
    // If the previous residual is large, then mark this residual as an outlier.
    // In this scenario the outlier components are larger than other components.
    if (accurateResidualHistory.size()) {
      for (int i = 0; i < _ad.codedComponents(); i++) {
        if (std::abs(accurateResidualHistory.get(0)[i]) >=
            GeometryArithmeticCodingContext::kHighGroupCtxThr) {
          outliers[i] = true;
        }
      }
    }
  }

  // Compute expected residual value. The expected value is zero in most cases,
  // but for regualarly sampled meshes the more accurate predictors can produce
  // a sequence of residuals with similar values.
  ASubVec expectedResidual = 0;
  if (predSet.isAccurate && info.deltaCodeResidual &&
      accurateResidualHistory.size() >= 3) {
    expectedResidual =
      computeExpectedValue(accurateResidualHistory, _ad.codedComponents());
  }

  const auto predIndex =
    predSet.count > 1 ? _ad.decodePredictorIndex(ctxIndex) : 0;
  assert(predIndex >= 0 && predIndex < 4);

  auto* const attribute =
    attributes.data() + attrIndex * _ctx->componentsPerVector();
  const auto& pred = predSet.preds[predIndex];
  if (!pred.has_value()) {
    const auto subDimStart = _predictor->firstDim();
    const auto directBits = _ctx->directBits().data() + subDimStart;
    _ad.decodeAttribute(residual, directBits);
  } else {
    _ad.decodeResidual(residual, ctxIndex, outliers.data());
    residual += expectedResidual;
  }
  _predictor->computeAttribute(pred, residual, attribute);
  _predictor->clampValue(attribute);

  if (predConfig == PredictionConfig::ZERO_NEIGHBORS) {  // new CC
    _predictor->addToPredictorsCache(attrIndex);
  }
  if (predSet.isAccurate) {
    accurateResidualHistory.push(residual);
  }

  if (1) {
    _log << "attribute " << attrIndex << '\n';
    _log << "\t attr = ";
    for (int32_t k = 0; k < activeComponentsPerVector; ++k) {
      _log << attribute[k] << " ";
    }
    _log << '\n';
    _log << "\t res = ";
    const auto residualSize = _ad.codedComponents();
    for (int32_t k = 0; k < residualSize; ++k) {
      _log << residual[k] << " ";
    }
    _log << '\n';
    if (pred.has_value()) {
      _log << "\t pred = ";
      for (int32_t k = 0; k < _ad.codedComponents(); ++k) {
        _log << pred.value()[k] << " ";
      }
    }
    _log << "\t predIndex = " << predIndex << '\n';
    AttributePredictionInfo pinfo;
    _ctx->predictionNeighborhoodInfo(attrIndex, pinfo);
    const auto& vp0 = pinfo.neighbs[0].gpred;
    const auto& vp1 = pinfo.neighbs[1].gpred;
    const auto& ap0 = pinfo.neighbs[0].apred;
    const auto& ap1 = pinfo.neighbs[1].apred;
    _log << "\t vpred0 = " << vp0 << '\n';
    _log << "\t vpred1 = " << vp1 << '\n';
    _log << "\t apred0 = " << ap0 << '\n';
    _log << "\t apred1 = " << ap1 << '\n';
    _log << "\t ctxIndex = " << ctxIndex << '\n';
    _log.flush();
  }

  return Error::OK;
}

}  // namespace pmc
