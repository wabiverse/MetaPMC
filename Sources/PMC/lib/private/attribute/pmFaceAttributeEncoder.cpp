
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

#include <lib/private/attribute/pmFaceAttributeEncoder.hpp>
#include <lib/private/attribute/pmFaceAttributePredictor.hpp>

namespace pmc {
Error
FaceAttributeEncoder::init(const AttributeEncodingParameters& params)
{
  // allocate predictor
  switch (params.predictionStrategy) {
  case PredictionStrategy::LINEAR:
    _predictor = std::make_unique<FaceAttributeLinearPredictor>(*_ctx);
    break;

    case PredictionStrategy::GEOMETRY_GUIDED:
    _predictor = std::make_unique<FaceAttributeGeometryGuidedPredictor>(*_ctx);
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

  _connectivityEncoder =
    std::make_unique<FaceAttributeConnectivityEncoder>(*_faceAttrCtx);
  _connectivityEncoder->setLog(_log);
  return _connectivityEncoder->init();
}


Error
FaceAttributeEncoder::encodeMeshpart(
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
    _reordering.map() = geomReordering.faceMap();
    _reordering.inverseMap() = geomReordering.inverseFaceMap();
  }

  for (int firstComponent = 0; firstComponent < _ctx->componentsPerVector();
       firstComponent += MaxAttributeCodedComponentCount) {
    const int componentCount = std::min(
      _ctx->componentsPerVector() - firstComponent,
      MaxAttributeCodedComponentCount);
    auto ret = _predictor->start(firstComponent, componentCount);
    _ae.startSubVec(firstComponent, componentCount);
    if (ret != Error::OK) {
      return ret;
    }

    const auto& info = _ctx->attributeMeshpartInfo();
    const auto attributeCount = info.vectorCount;
    const auto componentsPerVector = info.componentsPerVector;
    const auto subDimStart = _predictor->firstDim();
    const auto directBits = _ctx->directBits().data() + subDimStart;
    const auto& attributes = _ctx->attributes();
    const auto& iamap = _reordering.inverseMap();
    AttributePredictorSet predSet;
    ASubVec residual(0);
    for (int32_t a = 0; a < attributeCount; ++a) {
      const auto attrIndex = iamap[a];
      assert(attrIndex >= 0 && attrIndex < attributeCount);

      const auto predConfig =
        _predictor->computePredictors(attrIndex, predSet);
      for (int32_t p = 0; p < predSet.count; ++p) {
        _predictor->clampPrediction(predSet.preds[p]);
      }

      const auto* const attribute =
        attributes.data() + attrIndex * componentsPerVector;
      const auto ctxIndex = predSet.predInfo ? 5 : int32_t(predConfig);
      int32_t predIndex = 0;
      if (
        predSet.count > 1) {  // choose predictor leading to the lowest bitrate
        auto minBits = std::numeric_limits<int32_t>::max();
        for (int32_t p = 0; p < predSet.count; ++p) {
          const auto& pred = predSet.preds[p];
          _predictor->computeResidual(attribute, pred, residual);
          auto bits = _ae.estimatePredictorIndexBits(p, ctxIndex);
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

      if (predConfig == PredictionConfig::ZERO_NEIGHBORS) {  // new CC
        _predictor->addToPredictorsCache(attrIndex);
      }
#if PMC_CODEC_DUMP_STATS
    ++_freqs[int32_t(predConfig)][predIndex];
#endif  // PMC_CODEC_DUMP_STATS

    if (1) {
      const auto& fmap = geomReordering.faceMap();
      const auto& amap = _reordering.map();
      _log << "attribute " << a << '\n';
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
      for (int k = 0; k < 3; ++k) {
        gp0[k] = gp0[k] == -1 ? -1 : fmap[gp0[k]];
        gp1[k] = gp1[k] == -1 ? -1 : fmap[gp1[k]];
      }
      _log << "\t gpred0 = " << gp0 << '\n';
      _log << "\t gpred1 = " << gp1 << '\n';
      auto ap0 = pinfo.neighbs[0].apred;
      auto ap1 = pinfo.neighbs[1].apred;
      for (int k = 0; k < 3; ++k) {
        ap0[k] = ap0[k] == -1 ? -1 : amap[ap0[k]];
        ap1[k] = ap1[k] == -1 ? -1 : amap[ap1[k]];
      }
      _log << "\t apred0 = " << ap0 << '\n';
      _log << "\t apred1 = " << ap1 << '\n';
      _log << "\t ctxIndex = " << ctxIndex << '\n';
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
FaceAttributeEncoder::computeAttributeBuffersAfterDecoding(
  const GeometryReorderingInfo& geomReordering,
  AttributeMeshpartBuffers& buffers) const
{
  if (_ctx->geomCtx()->connectivityRegularized()) {
    return computeAttributeBuffersAfterDecodingConnReg(
      geomReordering, buffers);
  }

  const auto& info = _ctx->attributeMeshpartInfo();
  const auto vectorCount = _ctx->hasDeduplicatedValues() 
      ? _ctx->faceCount()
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
    const auto& faceToAttributeMap = _ctx->attributeIndices();
    const auto faceCount = _ctx->faceCount();
    for (int32_t findex = 0; findex < faceCount; ++findex) {
      const auto aindex0 = faceToAttributeMap[findex];
      const auto shift = aindex0 * componentsPerVector;
      const auto aindex1 = dmap[findex];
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

  const auto &faceToAttributeMap = _ctx->attributeIndices();
  const auto &ifmap = geomReordering.inverseFaceMap();
  auto& reorderedIndices = buffers.indices;
  for (int32_t i = 0; i < indexCount; ++i) {
    const auto findex = ifmap[i];
    assert(findex >= 0 && findex < int32_t(ifmap.size()));
    const auto aindex = faceToAttributeMap[findex];
    assert(aindex >= 0 && aindex < vectorCount);
    reorderedIndices.vectorAtIndex<int32_t>(i)[0] = dmap[aindex];
  }

  return Error::OK;
}

Error
FaceAttributeEncoder::computeAttributeBuffersAfterDecodingConnReg(
  const GeometryReorderingInfo& geomReordering,
  AttributeMeshpartBuffers& buffers) const
{
  const auto geomCtx = _ctx->geomCtx();
  const auto faceCount0 = geomCtx->reconFaceCount();
  const auto faceCount = _ctx->faceCount();
  const auto& info = _ctx->attributeMeshpartInfo();
  const auto vectorCount = _ctx->hasExplicitIndices()
    ? info.vectorCount
    : faceCount0;
  const auto indexCount = _ctx->hasExplicitIndices()
      ? faceCount0
      : 0;
  const auto dim = info.componentsPerVector;
  const auto status = checkAttributeMeshpartBuffers(
    buffers, size_t(vectorCount), size_t(dim), size_t(indexCount));
  if (status != Error::OK) {
    return status;
  }

  const auto dmap = _ctx->hasDeduplicatedValues()
    ? geomReordering.faceMap().data()
    : _reordering.map().data();
  const auto& attributes = _ctx->attributes();
  const auto& faceToAttributeMap = _ctx->attributeIndices();
  const auto& origin = _ctx->attributeOrigin();
  std::vector<int32_t> reorderedValues(faceCount * dim);

  if (_ctx->hasDeduplicatedValues()) {
    for (int32_t findex = 0; findex < faceCount; ++findex) {
      const auto aindex0 = faceToAttributeMap[findex];
      const auto aindex1 = dmap[findex];
      const auto att0 = attributes.data() + aindex0 * dim;
      const auto att1 = reorderedValues.data() + aindex1 * dim;
      for (int32_t k = 0; k < dim; ++k) {
        att1[k] = att0[k] + origin[k];
      }
    }
  } else if (!_ctx->hasExplicitIndices()) {
    for (int32_t findex = 0, c = 0; findex < faceCount; ++findex) {
      const auto aindex1 = dmap[findex];
      auto att1 = reorderedValues.data() + aindex1 * dim;
      for (int32_t k = 0; k < dim; ++k, ++c) {
        att1[k] = attributes[c] + origin[k];
      }
    }
  } else {
    for (int32_t aindex = 0, c = 0; aindex < vectorCount; ++aindex) {
      const auto aindex1 = dmap[aindex];
      auto outAtt = buffers.values.vectorAtIndex<int32_t>(aindex1);
      for (int32_t k = 0; k < dim; ++k, ++c) {
        outAtt[k] = attributes[c] + origin[k];
      }
    }
  }

  const auto& regularizedEdges = geomCtx->regularizedEdges();
  const auto& ifmap = geomReordering.inverseFaceMap();
  if (!info.explicitIndices) {
    for (int32_t f0 = 0, f1 = 0, c = 0; f1 < faceCount; ++f1) {
      const auto outAtt0 = buffers.values.vectorAtIndex<int32_t>(f0++);
      for (int32_t k = 0; k < dim; ++k, ++c) {
        outAtt0[k] = reorderedValues[c];
      }
      if (regularizedEdges[ifmap[f1]] >= 0) {
        const auto outAtt1 = buffers.values.vectorAtIndex<int32_t>(f0++);
        for (int32_t k = 0; k < dim; ++k) {
          outAtt1[k] = outAtt0[k];
        }
      }
    }
    return Error::OK;
  }

  for (int32_t f0 = 0, f1 = 0; f1 < faceCount; ++f1) {
    const auto findex = ifmap[f1];
    const auto aindex = faceToAttributeMap[findex];
    auto& outAtt0 = buffers.indices.vectorAtIndex<int32_t>(f0++)[0];
    outAtt0 = dmap[aindex];
    if (regularizedEdges[findex] >= 0) {
      auto& outAtt1 = buffers.indices.vectorAtIndex<int32_t>(f0++)[0];
      outAtt0 = outAtt1;
    }
  }

  return Error::OK;
}

}  // namespace pmc
