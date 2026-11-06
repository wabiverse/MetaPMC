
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

#include <lib/private/attribute/pmCornerVertexAttributePredictor.hpp>
#include <lib/private/attribute/pmVertexAttributeEncoder.hpp>

namespace pmc {
Error
VertexAttributeEncoder::init(const AttributeEncodingParameters& params)
{
  // allocate predictor
  switch (params.predictionStrategy) {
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

  const auto ret = AttributeEncoder::init(params);
  if (ret != Error::OK) {
    return ret;
  }

  if (!_ctx->hasExplicitIndices() &&
      !_ctx->hasDeduplicatedValues()) {
    _connectivityEncoder.reset(nullptr);
    return Error::OK;
  }

  const AttributeIndicesCodingStrategy indicesCodingStrategy =
    computeIndicesCodingStrategy(params);
  switch (indicesCodingStrategy) {
    case AttributeIndicesCodingStrategy::CORNER_BASED:
      _connectivityEncoder =
        std::make_unique<VertexAttributeConnectivityCornerBasedEncoder>(
          *_vertexAttrCtx, false);
      break;

    case AttributeIndicesCodingStrategy::CORNER_BASED_WITH_TRAVERSAL:
      _connectivityEncoder =
        std::make_unique<VertexAttributeConnectivityCornerBasedEncoder>(
          *_vertexAttrCtx, true);
      break;

    case AttributeIndicesCodingStrategy::VERTEX_BASED:
      _connectivityEncoder =
        std::make_unique<VertexAttributeConnectivityVertexBasedEncoder>(
          *_vertexAttrCtx);
      break;

    default: return Error::ATTRIBUTE_MESHPART_TRAVERSAL_MODE_NOT_SUPPORTED;
  }
  _connectivityEncoder->setLog(_log);
  return _connectivityEncoder->init();
}

bool
VertexAttributeEncoder::needsTraversal(const AttributeEncodingParameters& params) const 
{
  if (_ctx->geomCtx()->hasDeduplicatedGeometry()) {
    // Traversal is always required if the geometry was deduplicated.
    return true;
  }
  if (!_ctx->hasExplicitIndices() && !_ctx->hasDeduplicatedValues()) {
    // Don't use traverser when there are no indices to be encoded.
    return false;
  }
  if (
    params.indicesCodingStrategy == AttributeIndicesCodingStrategy::ADAPTIVE
    || params.indicesCodingStrategy
      == AttributeIndicesCodingStrategy::VERTEX_BASED) {
    // Don't use traverser when indices are encoded per-vertex or adaptively.
    return false;
  }
  // Otherwise use traverser for non VERTEX_BASED indices encoders.
  return true;
}

TraversalStrategy
VertexAttributeEncoder::computeTraversalStrategy(
    const AttributeEncodingParameters& params) const
{
  const bool useTraverser = needsTraversal(params);
  if (!useTraverser) {
    return TraversalStrategy::GEOMETRY_DEFINED;
  }

  if (params.traversalStrategy == TraversalStrategy::ADAPTIVE) {
    return TraversalStrategy::CONNECTIVITY_GUIDED;
  }
  if (params.traversalStrategy != TraversalStrategy::GEOMETRY_DEFINED) {
    return params.traversalStrategy;
  }
  return TraversalStrategy::GEOMETRY_GUIDED;
}

AttributeIndicesCodingStrategy
VertexAttributeEncoder::computeIndicesCodingStrategy(
    const AttributeEncodingParameters& params) const
{
  AttributeIndicesCodingStrategy indicesCodingStrategy =
    params.indicesCodingStrategy;
  if (indicesCodingStrategy == AttributeIndicesCodingStrategy::ADAPTIVE) {
    indicesCodingStrategy = AttributeIndicesCodingStrategy::VERTEX_BASED;
  }
  return indicesCodingStrategy;
}

Error
VertexAttributeEncoder::encodeMeshpart(
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering)
{
  if (_ctx->hasExplicitIndices() ||
      _ctx->hasDeduplicatedValues()) {
    auto ret = _connectivityEncoder->encode(
        geomCtx, geomReordering, _reordering, _ae.indicesEncoder());
    if (ret != Error::OK) {
      return ret;
    }
  } else {
    _reordering.map() = geomReordering.vertexMap();
    _reordering.inverseMap() = geomReordering.inverseVertexMap();
  }

  if (_traverser) {
    auto ret = _vertexAttrCtx->computeCornerTable(&geomReordering);
    if (ret != Error::OK) {
      return ret;
    }
  }

  auto ret = encodeAttributeValues(geomReordering);
  if (ret != Error::OK) {
    return ret;
  }
  return Error::OK;
}

Error
VertexAttributeEncoder::computeAttributeBuffersAfterDecoding(
  const GeometryReorderingInfo& geomReordering,
  AttributeMeshpartBuffers& buffers) const
{
  const auto& info = _ctx->attributeMeshpartInfo();
  const auto vectorCount = _ctx->hasDeduplicatedValues() 
      ? _ctx->vertexCount()
      : info.vectorCount;
  const auto indexCount = _ctx->hasExplicitIndices() 
      ? info.indexCount
      : 0;
  const auto componentsPerVector = info.componentsPerVector;
  const auto status = checkAttributeMeshpartBuffers(
    buffers, size_t(vectorCount), size_t(componentsPerVector),
    size_t(indexCount));
  if (status != Error::OK) {
    return status;
  }

  const auto dmap = attributeIndicesAfterDecoding(geomReordering);
  const auto& attributes = _ctx->attributes();
  const auto& origin = _ctx->attributeOrigin();
  auto& reorderedValues = buffers.values;

  if (_ctx->hasDeduplicatedValues()) {
    const auto& vertexToAttributeMap = _ctx->attributeIndices();
    const auto vertexCount = _ctx->vertexCount();
    for (int32_t vindex = 0; vindex < vertexCount; ++vindex) {
      const auto aindex0 = vertexToAttributeMap[vindex];
      const auto shift = aindex0 * componentsPerVector;
      const auto aindex1 = dmap[vindex];
      auto outAtt = reorderedValues.vectorAtIndex<int32_t>(aindex1);
      for (int32_t k = 0; k < componentsPerVector; ++k) {
        outAtt[k] = attributes[shift + k] + origin[k];
      }
    }
  } else {
    for (int32_t aindex = 0, c = 0; aindex < vectorCount; ++aindex) {
      auto outAtt = reorderedValues.vectorAtIndex<int32_t>(dmap[aindex]);
      for (int32_t k = 0; k < componentsPerVector; ++k, ++c) {
        outAtt[k] = attributes[c] + origin[k];
      }
    }
  }

  if (!info.explicitIndices) {
    return Error::OK;
  }

  const auto &vertexToAttributeMap = _ctx->attributeIndices();
  const auto &ivmap = geomReordering.inverseVertexMap();
  auto& reorderedIndices = buffers.indices;
  for (int32_t i = 0; i < indexCount; ++i) {
    const auto vindex = ivmap[i];
    assert(vindex >= 0 && vindex < int32_t(ivmap.size()));
    const auto aindex = vertexToAttributeMap[vindex];
    assert(aindex >= 0 && aindex < vectorCount);
    reorderedIndices.vectorAtIndex<int32_t>(i)[0] = dmap[aindex];
  }

  return Error::OK;
}

}  // namespace pmc
