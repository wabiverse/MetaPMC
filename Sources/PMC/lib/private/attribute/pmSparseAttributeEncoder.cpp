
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

#include <lib/private/attribute/pmSparseAttributeEncoder.hpp>
#include <lib/private/attribute/pmSparseAttributePredictor.hpp>

namespace pmc {
Error
SparseAttributeEncoder::init(const AttributeEncodingParameters& params)
{
  // allocate predictor
  switch (params.predictionStrategy) {
    case PredictionStrategy::LINEAR:
      _predictor = std::make_unique<SparseAttributeLinearPredictor>(*_ctx);
      break;

    default: return Error::ATTRIBUTE_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  }

  const auto ret = AttributeEncoder::init(params);
  if (ret != Error::OK) {
    return ret;
  }

  if (!_ctx->hasExplicitIndices() &&
      !_ctx->hasDeduplicatedValues()) {
    _indicesEncoder.reset(nullptr);
    return Error::OK;
  }

  _indicesEncoder = [&]() -> std::unique_ptr<SparseAttributeIndicesEncoder> {
    using AICS = AttributeIndicesCodingStrategy;
    switch (AICS(params.indicesCodingStrategy)) {
      default: return nullptr;
      case AICS::SKIP: return nullptr;
      case AICS::EDGE_BASED:
        return std::make_unique<SparseAttributeCreaseIndicesEncoder>(*_sparseAttrCtx);
      case AICS::SPARSE_BASED:
        return std::make_unique<SparseAttributeIndicesEncoder>(*_sparseAttrCtx);
    };
  }();

  if (!_indicesEncoder)
    return Error::OK;

  _indicesEncoder->setLog(_log);
  return _indicesEncoder->init();
}

Error
SparseAttributeEncoder::createTraverser(const AttributeEncodingParameters&)
{
  _traverser.reset(nullptr);
  return Error::OK;
}

Error
SparseAttributeEncoder::encodeMeshpart(
  const GeometryContext &geomCtx,
  const GeometryReorderingInfo &geomReordering)
{
  if (_indicesEncoder) {
    const auto ret = _indicesEncoder->encode(
      _ae.indicesEncoder(), geomReordering);
    if (ret != Error::OK) {
      return ret;
    }
  }

  const auto& info = _ctx->attributeMeshpartInfo();
  const auto attributeCount = info.vectorCount;
  const auto componentsPerVector = info.componentsPerVector;
  const auto subDimStart = _predictor->firstDim();
  const auto directBits = _ctx->directBits().data() + subDimStart;
  const auto& attributes = _ctx->attributes();
  auto &amap = _reordering.map();
  auto &iamap = _reordering.inverseMap();
  for(int32_t a = 0; a < attributeCount; ++a) { // no reordering applied
    iamap[a] = amap[a] = a;
  }

  // For crease attributes, edge-based strategy already encoded
  // crease lengths, which are treated as attribute values,
  // so the rest can be skipped. However, if attribute values are
  // other types, say sharpness, then we still need to code
  // those values below.
  const auto indicesCodingStrategy =
    AttributeIndicesCodingStrategy(_amph.amph_indices_coding_strategy);
  if (indicesCodingStrategy == AttributeIndicesCodingStrategy::EDGE_BASED) {
    return Error::OK;
  }

  for (int firstComponent = 0; firstComponent < info.componentsPerVector;
       firstComponent += MaxAttributeCodedComponentCount) {
    const int componentCount = std::min(
      info.componentsPerVector - firstComponent,
      MaxAttributeCodedComponentCount);

    auto ret = _predictor->start(firstComponent, componentCount);
    if (ret != Error::OK) {
      return ret;
    }

    ret = _ae.startSubVec(firstComponent, componentCount);
    if (ret != Error::OK) {
      return ret;
    }

    AttributePredictorSet predSet;
    ASubVec residual(0);
    for (int32_t attrIndex = 0; attrIndex < attributeCount; ++attrIndex) {
      const auto predConfig =
        _predictor->computePredictors(attrIndex, predSet);
      assert(predConfig == PredictionConfig::ZERO_NEIGHBORS);

      const auto* const attribute =
        attributes.data() + attrIndex * componentsPerVector;
      const auto ctxIndex = 0;
      int32_t predIndex = 0;
      if (
        predSet.count > 1) {  // choose predictor leading to the lowest bitrate
        auto minBits = std::numeric_limits<int32_t>::max();
        for (int32_t p = 0; p < predSet.count; ++p) {
          const auto& pred = predSet.preds[p];
          auto bits = _ae.estimatePredictorIndexBits(p, ctxIndex);
          _predictor->computeResidual(attribute, pred, residual);
          if (!pred.has_value()) {
            bits += _ae.estimateAttributeBits(residual.data(), directBits);
          } else {
            bits += _ae.estimateResidualBits(residual, ctxIndex);
          }
          if (bits < minBits) {
            minBits = bits;
            predIndex = p;
          }
        }
        _ae.encodePredictorIndex(predIndex, ctxIndex);
      }

      const auto& pred = predSet.preds[predIndex];
      _predictor->computeResidual(attribute, pred, residual);
      if (!pred.has_value()) {
        _ae.encodeAttribute(residual.data(), directBits);
      } else {
        _ae.encodeResidual(residual, ctxIndex);
      }

      if (predConfig == PredictionConfig::ZERO_NEIGHBORS) {
        _predictor->addToPredictorsCache(attrIndex);
      }
      _predictor->updatePredictionCosts(attrIndex, predConfig);
#if PMC_CODEC_DUMP_STATS
      ++_freqs[int32_t(predConfig)][predIndex];
#endif  // PMC_CODEC_DUMP_STATS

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
SparseAttributeEncoder::computeAttributeBuffersAfterDecoding(
  const GeometryReorderingInfo& geomReordering,
  AttributeMeshpartBuffers& buffers) const
{
  const auto& info = _ctx->attributeMeshpartInfo();
  assert(!_ctx->hasDeduplicatedValues());
  const auto vectorCount = info.vectorCount;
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
  for (int32_t aindex = 0, c = 0; aindex < vectorCount; ++aindex) {
    auto outAtt = reorderedValues.vectorAtIndex<int32_t>(dmap[aindex]);
    for (int32_t k = 0; k < componentsPerVector; ++k, ++c) {
      outAtt[k] = attributes[c] + origin[k];
    }
  }

  if (!info.explicitIndices) {
    return Error::OK;
  }

  const auto &indices = _ctx->attributeIndices();
  auto& reorderedIndices = buffers.indices;
  for (int32_t i = 0; i < indexCount; ++i) {
    reorderedIndices.vectorAtIndex<int32_t>(i)[0] = indices[i];
  }

  return Error::OK;
}

}  // namespace pmc
