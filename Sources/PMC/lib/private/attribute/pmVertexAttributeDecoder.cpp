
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

#include <lib/private/attribute/pmVertexAttributeDecoder.hpp>
#include <lib/private/attribute/pmCornerVertexAttributePredictor.hpp>

namespace pmc {

Error
VertexAttributeDecoder::init(
  const AttributeMeshpart& attributeMeshpart, const GeometryContext& geomCtx)
{
  // allocate predictor
    const auto predictionStrategy =
      PredictionStrategy(_amph.amph_prediction_strategy);

  switch (predictionStrategy) {
    case PredictionStrategy::LINEAR:
      _predictor = std::make_unique<CornerVertexAttributeLinearPredictor>(*_ctx);
      break;

    case PredictionStrategy::TEX_COORD_GEOMETRY_GUIDED:
      [[fallthrough]];
    case PredictionStrategy::GEOMETRY_GUIDED:
      _predictor = std::make_unique<CornerVertexAttributeGeometryGuidedPredictor>(*_ctx);
      break;

    case PredictionStrategy::UNITARY_NORMAL_VECTOR:
      _predictor = std::make_unique<CornerVertexAttributeNormalPredictor>(*_ctx);
      break;

    case PredictionStrategy::UNITARY_OCTAHEDRAL_NORMAL_VECTOR:
      _predictor = std::make_unique<CornerVertexAttributeOctahedralNormalPredictor>(*_ctx);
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

  // initialize connectivity encoder
  const auto indicesCodingStrategy =
  AttributeIndicesCodingStrategy(_amph.amph_indices_coding_strategy);
  switch (indicesCodingStrategy) {
    case AttributeIndicesCodingStrategy::CORNER_BASED:
      _connectivityDecoder =
          std::make_unique<VertexAttributeConnectivityCornerBasedDecoder>(*_vertexAttrCtx, false);
      break;

    case AttributeIndicesCodingStrategy::CORNER_BASED_WITH_TRAVERSAL:
      _connectivityDecoder =
          std::make_unique<VertexAttributeConnectivityCornerBasedDecoder>(*_vertexAttrCtx, true);
      break;

    case AttributeIndicesCodingStrategy::VERTEX_BASED:
      _connectivityDecoder =
          std::make_unique<VertexAttributeConnectivityVertexBasedDecoder>(*_vertexAttrCtx);
      break;

    default: return Error::ATTRIBUTE_MESHPART_TRAVERSAL_MODE_NOT_SUPPORTED;
  }
  _connectivityDecoder->setLog(_log);
  return _connectivityDecoder->init();
}


Error
VertexAttributeDecoder::decodeMeshpart(const GeometryContext& geomCtx)
{
  auto& vertexToAttributeMap = _vertexAttrCtx->attributeIndices();
  auto& attributeToVertexMap = _vertexAttrCtx->attributeToVertexMap();

  if (_ctx->hasExplicitIndices() ||
      _ctx->hasDeduplicatedValues()) {
    auto ret = _connectivityDecoder->decode(
        geomCtx, _ad.indicesDecoder(), vertexToAttributeMap, attributeToVertexMap);
    if (ret != Error::OK) {
      return ret;
    }
  } else {
    const auto vertexCount = geomCtx.reconVertexCount();
    const auto attributeCount = _ctx->vectorCount();
    assert(attributeCount == geomCtx.reconVertexCount());
    for(int32_t v = 0; v < attributeCount; ++v) {
      attributeToVertexMap[v] = vertexToAttributeMap[v] = v;
    }
  }

  if (_traverser) {
    auto ret = _vertexAttrCtx->computeCornerTable();
    if (ret != Error::OK) {
      return ret;
    }
  }

  return decodeAttributeValues();
}

}  // namespace pmc
