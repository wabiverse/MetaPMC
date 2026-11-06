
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

#include <lib/private/attribute/pmFaceAttributeDecoder.hpp>
#include <lib/private/attribute/pmFaceAttributePredictor.hpp>
#include <lib/private/pmConnectivityRegularizer.hpp>

namespace pmc {

Error
FaceAttributeDecoder::init(
  const AttributeMeshpart& attributeMeshpart, const GeometryContext& geomCtx)
{
  // allocate predictor
  const auto predictionStrategy =
    PredictionStrategy(_amph.amph_prediction_strategy);

  switch (predictionStrategy) {
  case PredictionStrategy::LINEAR:
    _predictor = std::make_unique<FaceAttributeLinearPredictor>(*_ctx);
    break;

  case PredictionStrategy::GEOMETRY_GUIDED:
    _predictor = std::make_unique<FaceAttributeGeometryGuidedPredictor>(*_ctx);
    break;

  default: return Error::ATTRIBUTE_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  }

  auto ret = AttributeDecoder::init(attributeMeshpart, geomCtx);
  if (ret != Error::OK) {
    return ret;
  }

  if (!_ctx->hasExplicitIndices() &&
      !_ctx->hasDeduplicatedValues()) {
    _connectivityDecoder.reset(nullptr);
    return Error::OK;
  }

  _connectivityDecoder =
  std::make_unique<FaceAttributeConnectivityDecoder>(*_faceAttrCtx);
  _connectivityDecoder->setLog(_log);
  return _connectivityDecoder->init();
}


Error
FaceAttributeDecoder::decodeMeshpart(const GeometryContext& geomCtx)
{
  auto& faceToAttributeMap = _faceAttrCtx->attributeIndices();
  auto& attributeToFaceMap = _faceAttrCtx->attributeToFaceMap();

  if (_ctx->hasExplicitIndices() ||
      _ctx->hasDeduplicatedValues()) {
    auto ret = _connectivityDecoder->decode(
        geomCtx, _ad.indicesDecoder(), faceToAttributeMap, attributeToFaceMap);
    if (ret != Error::OK) {
      return ret;
    }
  } else {
    const auto faceCount = geomCtx.codedFaceCount();
    const auto attributeCount = _ctx->vectorCount();
    assert(attributeCount == faceCount);
    for(int32_t v = 0; v < attributeCount; ++v) {
      attributeToFaceMap[v] = faceToAttributeMap[v] = v;
    }
  }

  auto ret = decodeValues();
  if (ret != Error::OK) {
    return ret;
  }

  // Undo connectivity regularization consistent with geometry.
  return ConnectivityRegularizer::undoRegularization(geomCtx, *_faceAttrCtx);
}

Error
FaceAttributeDecoder::decodeValues()
{
  for (int firstComponent = 0; firstComponent < _ctx->componentsPerVector();
       firstComponent += MaxAttributeCodedComponentCount) {
    const int numComponents = std::min(
      _ctx->componentsPerVector() - firstComponent,
      MaxAttributeCodedComponentCount);
    auto ret = _predictor->start(firstComponent, numComponents);
    _ad.startSubVec(firstComponent, numComponents);
    if (ret != Error::OK) {
      return ret;
    }

    const auto& info = _ctx->attributeMeshpartInfo();
    const auto attributeCount = info.vectorCount;
    const auto componentsPerVector = info.componentsPerVector;
    const auto subDimStart = _predictor->firstDim();
    const auto directBits = _ctx->directBits().data() + subDimStart;
    auto& attributes = _ctx->attributes();
    AttributePredictorSet predSet;
    ASubVec residual(0);
    for (int32_t attrIndex = 0; attrIndex < attributeCount; ++attrIndex) {
      const auto predConfig =
        _predictor->computePredictors(attrIndex, predSet);
      for (int32_t p = 0; p < predSet.count; ++p) {
        _predictor->clampPrediction(predSet.preds[p]);
      }

      const auto ctxIndex = predSet.predInfo ? 5 : int32_t(predConfig);
      const auto predIndex =
        predSet.count > 1 ? _ad.decodePredictorIndex(ctxIndex) : 0;
      assert(predIndex >= 0 && predIndex < 4);

      auto* const attribute =
        attributes.data() + attrIndex * componentsPerVector;
      const auto& pred = predSet.preds[predIndex];
      if (!pred.has_value()) {
        _ad.decodeAttribute(residual, directBits);
      } else {
        _ad.decodeResidual(residual, ctxIndex);
      }
      _predictor->computeAttribute(pred, residual, attribute);
      _predictor->clampValue(attribute);

      if (predConfig == PredictionConfig::ZERO_NEIGHBORS) {  // new CC
        _predictor->addToPredictorsCache(attrIndex);
      }

      if (1) {
        _log << "attribute " << attrIndex << '\n';
        _log << "\t attr = ";
        for (int32_t k = 0; k < componentsPerVector; ++k) {
          _log << attribute[k] << " ";
        }
        _log << '\n';
        _log << "\t res = ";
        for (int32_t k = 0; k < componentsPerVector; ++k) {
          _log << residual[k] << " ";
        }
        _log << '\n';
        if (pred.has_value()) {
          _log << "\t pred = ";
          for (int32_t k = 0; k < componentsPerVector; ++k) {
            _log << pred.value()[k] << " ";
          }
        }
        _log << "\t predIndex = " << predIndex << '\n';
        AttributePredictionInfo pinfo;
        _ctx->predictionNeighborhoodInfo(attrIndex, pinfo);
        auto gp0 = pinfo.neighbs[0].gpred;
        auto gp1 = pinfo.neighbs[1].gpred;
        _log << "\t gpred0 = " << gp0 << '\n';
        _log << "\t gpred1 = " << gp1 << '\n';
        auto ap0 = pinfo.neighbs[0].apred;
        auto ap1 = pinfo.neighbs[1].apred;
        _log << "\t apred0 = " << ap0 << '\n';
        _log << "\t apred1 = " << ap1 << '\n';
        _log << "\t ctxIndex = " << ctxIndex << '\n';
        _log.flush();
      }
    }
  }

  return Error::OK;
}

}  // namespace pmc
