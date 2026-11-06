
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

#include <lib/private/attribute/pmSparseAttributeDecoder.hpp>
#include <lib/private/attribute/pmSparseAttributePredictor.hpp>

namespace pmc {

Error
SparseAttributeDecoder::init(
  const AttributeMeshpart& attributeMeshpart, const GeometryContext& geomCtx)
{
  // allocate predictor
  const auto predictionStrategy =
    PredictionStrategy(_amph.amph_prediction_strategy);

  switch (predictionStrategy) {
  case PredictionStrategy::LINEAR:
    _predictor = std::make_unique<SparseAttributeLinearPredictor>(*_ctx);
    break;

    default: return Error::ATTRIBUTE_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  }

  auto ret = AttributeDecoder::init(attributeMeshpart, geomCtx);
  if (ret != Error::OK) {
    return ret;
  }

  if (!_ctx->hasExplicitIndices() &&
      !_ctx->hasDeduplicatedValues()) {
    _indicesDecoder.reset(nullptr);
    return Error::OK;
  }

  _indicesDecoder = [&]() -> std::unique_ptr<SparseAttributeIndicesDecoder> {
    using AICS = AttributeIndicesCodingStrategy;
    switch (AICS(_amph.amph_indices_coding_strategy)) {
      default: return nullptr;
      case AICS::SKIP: return nullptr;
      case AICS::EDGE_BASED:
        return std::make_unique<SparseAttributeCreaseIndicesDecoder>(*_sparseAttrCtx);
      case AICS::SPARSE_BASED:
        return std::make_unique<SparseAttributeIndicesDecoder>(*_sparseAttrCtx);
    };
  }();

  if (!_indicesDecoder)
    return Error::OK;

  _indicesDecoder->setLog(_log);
  return _indicesDecoder->init();
}

Error
SparseAttributeDecoder::createTraverser()
{
  _traverser.reset(nullptr);
  return Error::OK;
}

Error
SparseAttributeDecoder::decodeMeshpart(const GeometryContext& geomCtx)
{
  if (_indicesDecoder) {
    const auto ret = _indicesDecoder->decode(_ad.indicesDecoder());
    if (ret != Error::OK) {
      return ret;
    }
  }

  const auto indicesCodingStrategy =
    AttributeIndicesCodingStrategy(_amph.amph_indices_coding_strategy);
  if (indicesCodingStrategy == AttributeIndicesCodingStrategy::EDGE_BASED) {
    return Error::OK;
  }

  const auto& info = _ctx->attributeMeshpartInfo();
  const auto attributeCount = info.vectorCount;
  const auto componentsPerVector = info.componentsPerVector;
  const auto subDimStart = _predictor->firstDim();
  const auto directBits = _ctx->directBits().data() + subDimStart;
  auto& attributes = _ctx->attributes();

  for (int firstComponent = 0; firstComponent < info.componentsPerVector;
       firstComponent += MaxAttributeCodedComponentCount) {
    const int componentCount = std::min(
      info.componentsPerVector - firstComponent,
      MaxAttributeCodedComponentCount);

    auto ret = _predictor->start(firstComponent, componentCount);
    if (ret != Error::OK) {
      return ret;
    }

    ret = _ad.startSubVec(firstComponent, componentCount);
    if (ret != Error::OK) {
      return ret;
    }

    AttributePredictorSet predSet;
    ASubVec residual(0);
    for (int32_t attrIndex = 0; attrIndex < attributeCount; ++attrIndex) {
      const auto predConfig =
        _predictor->computePredictors(attrIndex, predSet);
      assert(predConfig == PredictionConfig::ZERO_NEIGHBORS);

      const auto ctxIndex = 0;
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

      if (predConfig == PredictionConfig::ZERO_NEIGHBORS) {
        _predictor->addToPredictorsCache(attrIndex);
      }

      if (1) {
        _log << "attribute " << attrIndex << '\n';
        _log << "\t attr = ";
        for (int32_t k = 0; k < componentCount; ++k) {
          _log << attribute[firstComponent + k] << " ";
        }
        _log << '\n';
        _log << "\t res = ";
        for (int32_t k = 0; k < componentCount; ++k) {
          _log << residual[k] << " ";
        }
        _log << '\n';
        if (pred.has_value()) {
          _log << "\t pred = ";
          for (int32_t k = 0; k < componentCount; ++k) {
            _log << pred.value()[k] << " ";
          }
        }
        _log << "\t predIndex = " << predIndex << '\n';
        _log.flush();
      }
    }
  }
  _log.flush();
  return Error::OK;
}

}  // namespace pmc
