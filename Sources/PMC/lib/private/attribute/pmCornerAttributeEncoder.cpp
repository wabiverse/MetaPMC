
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

#include <lib/private/attribute/pmCornerAttributeEncoder.hpp>
#include <lib/private/attribute/pmCornerVertexAttributePredictor.hpp>

namespace pmc {

Error
CornerAttributeEncoder::init(const AttributeEncodingParameters& params)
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

  // initialize connectivity encoder
  const AttributeIndicesCodingStrategy indicesCodingStrategy =
    computeIndicesCodingStrategy(params);
  switch (indicesCodingStrategy) {
    case AttributeIndicesCodingStrategy::CORNER_BASED:
      _connectivityEncoder =
          std::make_unique<CornerConnectivityCornerBasedEncoder>(
            _cornerAttrCtx->attributeIndices(), _cornerAttrCtx->vectorCount(), false);
      break;

    case AttributeIndicesCodingStrategy::CORNER_BASED_WITH_TRAVERSAL:
      _connectivityEncoder =
          std::make_unique<CornerConnectivityCornerBasedEncoder>(
            _cornerAttrCtx->attributeIndices(), _cornerAttrCtx->vectorCount(), true);
      break;

    default: return Error::ATTRIBUTE_MESHPART_INDICES_CODING_STRATEGY_NOT_ALLOWED;
  }
  _connectivityEncoder->setLog(_log);
  return _connectivityEncoder->init(*_ctx->geomCtx());
}

AttributeIndicesCodingStrategy
CornerAttributeEncoder::computeIndicesCodingStrategy(
    const AttributeEncodingParameters& params) const
{
  AttributeIndicesCodingStrategy indicesCodingStrategy = params.indicesCodingStrategy;
  if (indicesCodingStrategy == AttributeIndicesCodingStrategy::ADAPTIVE) {
    if (_ctx->attributeType() == AttributeType::TEX_COORD) {
      indicesCodingStrategy = AttributeIndicesCodingStrategy::CORNER_BASED_WITH_TRAVERSAL;
    } else {
      indicesCodingStrategy = AttributeIndicesCodingStrategy::CORNER_BASED;
    }
  }
  return indicesCodingStrategy;
}

Error
CornerAttributeEncoder::encodeMeshpart(
  const GeometryContext& geomCtx, const GeometryReorderingInfo& geomReordering)
{

  if (_ctx->hasExplicitIndices() ||
      _ctx->hasDeduplicatedValues()) {
    auto ret = _connectivityEncoder->encode(
      geomCtx, false, geomReordering, _reordering, _ae.indicesEncoder());
    if (ret != Error::OK) {
      return ret;
    }
  } else {
    const auto cornerCount = geomCtx.codedIndexCount();
    auto &amap = _reordering.map();
    auto &iamap = _reordering.inverseMap();
    amap = geomReordering.cornerMap();
    for(int32_t c = 0; c < cornerCount; ++c) {
      iamap[amap[c]] = c;
    }
  }

  if (1) {
    _log << "attribute indices\n";
    const auto faceCount = geomCtx.codedFaceCount();
    const auto& vindices = geomCtx.indices();
    const auto& facesStartIndices = geomCtx.facesStartIndices();
    const auto& ifmap = geomReordering.inverseFaceMap();
    const auto& vmap = geomReordering.vertexMap();
    const auto& amap = _reordering.map();
    const auto& aindices = _cornerAttrCtx->attributeIndices();
    for (int32_t f = 0; f < faceCount; ++f) {
      const auto findex = ifmap[f];
      const auto i0 = facesStartIndices[findex];
      const auto i1 = facesStartIndices[findex + 1];
      _log << "\t\t f" << f << "[" << (i1 - i0) << "] ";
      for (int32_t i = i0; i < i1; ++i) {
        const auto vindex = vindices[i];
        const auto aindex = aindices[i];
        _log << vmap[vindex] << '/' << amap[aindex] << ' ';
      }
      _log << '\n';
    }
  }

  auto ret = _cornerAttrCtx->computeCornerTable(&geomReordering);
  if (ret != Error::OK) {
    return ret;
  }

  if (1) {
    const auto& amap = _reordering.map();
    const auto& aindices = _cornerAttrCtx->attributeIndices();
    const auto& cornerTable = _cornerAttrCtx->cornerTable();
    const auto cornerCount = cornerTable.cornerCount();
    _log << "corner table  [" << cornerCount << "]\n";
    for (int32_t c = 0; c < cornerCount; ++c) {
      _log << "\t" << c << " -> v=" << amap[cornerTable.vertex(c)]
           << " p=" << cornerTable.previous(c) << " p=" << cornerTable.next(c)
           << " o=" << cornerTable.opposite(c)
           << " i=" << amap[aindices[cornerTable.index(c)]] << '\n';
    }
  }

  ret = encodeAttributeValues(geomReordering);
  if (ret != Error::OK) {
    return ret;
  }

#if PMC_CODEC_DUMP_STATS
  for (int32_t ctxIndex = 0; ctxIndex < 5; ++ctxIndex) {
    auto& freq = _freqs[ctxIndex];
    std::cout << "\n\t------- ctxIndex = " << ctxIndex << " ------- \n";
    for (const auto& f : freq) {
      std::cout << "\t\t\t" << f.first << " -> " << f.second << '\n';
    }
    freq.clear();
  }
#endif  // PMC_CODEC_DUMP_STATS
  return Error::OK;
}

Error
CornerAttributeEncoder::computeAttributeBuffersAfterDecoding(
  const GeometryReorderingInfo& geomReordering,
  AttributeMeshpartBuffers& buffers) const
{
  const auto &info = _ctx->attributeMeshpartInfo();
  if (info.explicitIndices) {
    return computeAttributeBuffersAfterDecodingExplicitIndices(geomReordering, buffers);
  }

  return computeAttributeBuffersAfterDecodingImplicitIndices(geomReordering, buffers);
}

Error
CornerAttributeEncoder::computeAttributeBuffersAfterDecodingImplicitIndices(
  const GeometryReorderingInfo& geomReordering,
  AttributeMeshpartBuffers& buffers) const
{
  const auto& info = _cornerAttrCtx->attributeMeshpartInfo();
  const auto indexCount = _cornerAttrCtx->attributeIndexCount();
  assert(indexCount == _cornerAttrCtx->geometryIndexCount());
  const auto vectorCount = info.vectorCount;
  const auto componentsPerVector = info.componentsPerVector;
  const auto status = checkAttributeMeshpartBuffers(
    buffers, size_t(indexCount), size_t(componentsPerVector),
    size_t(0));
  if (status != Error::OK) {
    return status;
  }

  const auto faceCount = _cornerAttrCtx->faceCount();
  const auto& origin = _cornerAttrCtx->attributeOrigin();
  const auto& facesStartIndices = _cornerAttrCtx->facesStartIndices();
  const auto& indices = _cornerAttrCtx->attributeIndices();
  const auto& attributes = _cornerAttrCtx->attributes();
  const auto& amap = _reordering.map();
  const auto& ifmap = geomReordering.inverseFaceMap();
  auto& reorderedValues = buffers.values;
  for (int32_t findex1 = 0, cindex = 0; findex1 < faceCount; ++findex1) {
    const auto findex0 = ifmap[findex1];
    const auto k0 = facesStartIndices[findex0];
    const auto k1 = facesStartIndices[findex0 + 1];
    for (int32_t k = k0; k < k1; ++k) {
      const auto aindex = indices[k];
      const auto shift = aindex * componentsPerVector;
      auto outAtt = reorderedValues.vectorAtIndex<int32_t>(cindex++);
      for (int32_t c = 0; c < componentsPerVector; ++c) {
        outAtt[c] = attributes[shift + c] + origin[c];
      }
    }
  }
  
  return Error::OK;
}

Error
CornerAttributeEncoder::computeAttributeBuffersAfterDecodingExplicitIndices(
  const GeometryReorderingInfo& geomReordering,
  AttributeMeshpartBuffers& buffers) const
{
  const auto& info = _cornerAttrCtx->attributeMeshpartInfo();
  const auto indexCount = _cornerAttrCtx->attributeIndexCount();
  assert(indexCount == _cornerAttrCtx->geometryIndexCount());
  const auto vectorCount = info.vectorCount;
  const auto componentsPerVector = info.componentsPerVector;
  const auto status = checkAttributeMeshpartBuffers(
    buffers, size_t(vectorCount), size_t(componentsPerVector),
    size_t(indexCount));
  if (status != Error::OK) {
    return status;
  }

  const auto& amap = _reordering.map();
  const auto& attributes = _cornerAttrCtx->attributes();
  const auto& origin = _cornerAttrCtx->attributeOrigin();
  auto& reorderedValues = buffers.values;
  for (int32_t a = 0, c = 0; a < vectorCount; ++a) {
    const auto aindex = amap[a];
    assert(aindex >= 0 && aindex < vectorCount);
    auto outAtt = reorderedValues.vectorAtIndex<int32_t>(aindex);
    for (int32_t k = 0; k < componentsPerVector; ++k, ++c) {
      outAtt[k] = attributes[c] + origin[k];
    }
  }

  const auto geomCtx = _ctx->geomCtx();
  const auto hasConnReg = geomCtx->connectivityRegularized();
  const auto faceCount = geomCtx->reconFaceCount();
  const auto& facesStartIndices = hasConnReg
    ? geomCtx->originalFacesStartIndices()
    : geomCtx->facesStartIndices();
  const auto& indices = hasConnReg
    ? _cornerAttrCtx->attributeOriginalIndices()
    : _cornerAttrCtx->attributeIndices();
  const auto& ifmap = hasConnReg
    ? geomReordering.inverseFaceMapCR()
    : geomReordering.inverseFaceMap();
  auto& reorderedIndices = buffers.indices;
  for (int32_t findex1 = 0, i = 0; findex1 < faceCount; ++findex1) {
    const auto findex0 = ifmap[findex1];
    const auto k0 = facesStartIndices[findex0];
    const auto k1 = facesStartIndices[findex0 + 1];
    for (int32_t k = k0; k < k1; ++k) {
      reorderedIndices.vectorAtIndex<int32_t>(i++)[0] = amap[indices[k]];
    }
  }

  return Error::OK;
}

}  // namespace pmc
