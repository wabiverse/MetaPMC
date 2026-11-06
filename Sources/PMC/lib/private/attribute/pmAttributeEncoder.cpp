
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

#include <lib/private/attribute/pmAttributeEncoder.hpp>
#include <lib/private/geometry/pmGeometryArithmeticCodingContext.hpp>

#include <lib/private/xtd/bit.hpp>

namespace pmc {
size_t
AttributeEncoder::estimateMaxEncodedSize(
  const AttributeMeshpart& attribute, const AttributeEncodingParameters& params)
{
  const auto& info = attribute.info;
  const auto estimatedHeadersByteCount = 1024;
  const auto componentCount = info.vectorCount * info.componentsPerVector;
  const auto estimatedAttributesByteCount = componentCount * sizeof(int32_t);
  const auto estimatedIndicesByteCount =
    params.indicesCodingStrategy != AttributeIndicesCodingStrategy::SKIP
      && info.scope != AttributeScope::VERTEX
    ? info.indexCount * sizeof(int32_t)
    : 0;
  return size_t(
    estimatedHeadersByteCount + estimatedAttributesByteCount
    + estimatedIndicesByteCount);
}

Error
AttributeEncoder::initLog(const AttributeMeshpartInfo& info) {
  if (_log.is_open()) {
    _log.close();
  }

  _log.open(toLogFileName(
      "aenc_", info.frameOrderCount, info.attributeId, info.meshpartId));

  return Error::OK;
}

Error
AttributeEncoder::encode(
  const AttributeMeshpart& attributeMeshpart,
  const SequenceParameterSet& sps,
  const AttributeParameterSet& aps,
  const GeometryContext& geomCtx,
  const GeometryReorderingInfo& geomReordering,
  ByteBuffer& outputBuffer,
  const AttributeEncodingParameters& params)
{
  _status = initLog(attributeMeshpart.info);
  if (_status != Error::OK) {
    return _status;
  }

  // check inputs
  _status = check(
      attributeMeshpart, geomCtx, outputBuffer, params);
  if (_status != Error::OK) {
    return _status;
  }

  const auto componentsPerVector = attributeMeshpart.info.componentsPerVector;
  ABox bbox = computeBoundingBox(attributeMeshpart);
  AVec rangeBits = computeRangeBits(componentsPerVector, bbox);

  // NB: values are not requred to be in the range [0,2^bitdepth),
  // just that the range is within 2^bitdepth.
  for (int32_t k = 0; k < componentsPerVector; ++k) {
    if (rangeBits[k] > MaxAttributeMeshpartRangeLog2)
      return Error::ATTRIBUTE_MESHPART_VALUES_OUT_OF_RANGE;
  }

  // Context initialization will offset attribute data by -bbox.min because
  // the codec does not support signed non-predicted values.  However, for
  // normals predictors this is not desirable, since the maths needs the
  // signed representation.  The offset is saved for signalling and use
  // by the predictor for non-predicted values.
  AVec savedOrigin {0};
  AVec valueMax = bbox.max - bbox.min;
  switch (params.predictionStrategy) {
  case PredictionStrategy::GEOMETRY_GUIDED:
  case PredictionStrategy::TEX_COORD_GEOMETRY_GUIDED:
  case PredictionStrategy::LINEAR:
    break;
  case PredictionStrategy::UNITARY_OCTAHEDRAL_NORMAL_VECTOR:
    if (!attributeMeshpart.info.coordSys)
      valueMax = 2;
    else
      valueMax = 2 * int(std::round(float(attributeMeshpart.info.coordSys->scale)));
    [[fallthrough]];
  case PredictionStrategy::UNITARY_NORMAL_VECTOR:
    std::swap(savedOrigin, bbox.min);
  }

  // initialize attribute context
  bool deduplicateValues =
      params.deduplicateValuesBitfield & (1 << uint8_t(attributeMeshpart.info.scope));
  DeduplicationStrategy deduplicationStrategy = params.deduplicationStrategy;
  if (!deduplicateValues) {
    deduplicationStrategy = DeduplicationStrategy::SKIP;
  }

  _ctx->setCoordSystem(attributeMeshpart.info, bbox.min, valueMax);
  _status = _ctx->init(attributeMeshpart, geomCtx, geomReordering, deduplicationStrategy);
  if (_status != Error::OK) {
    return _status;
  }

  // Restore bbox for header and prediction
  if (params.predictionStrategy == PredictionStrategy::UNITARY_NORMAL_VECTOR)
    _ctx->attributeOrigin(std::move(savedOrigin));

#if PMC_CODEC_DUMP_STATS
  std::cout << "Attribute stats\n";
  std::cout << "\t Vector count " << _ctx->vectorCount() << '\n';
  std::cout << "\t Components per vector " << _ctx->componentsPerVector()
            << '\n';
  std::cout << "\t Index count " << _ctx->attributeIndexCount() << '\n';
  std::cout << "\t Type " << int32_t(_ctx->attributeType()) << '\n';
  std::cout << "\t Scope " << int32_t(_ctx->attributeScope()) << '\n';
  std::cout << "\t Explicit indices " << int32_t(_ctx->hasExplicitIndices()) << '\n';
  std::cout << "\t Deduplicated values " << int32_t(_ctx->hasDeduplicatedValues()) << '\n';
  std::cout << "\t Bit depth " << int32_t(_ctx->bitDepth()) << std::endl;
#endif  // PMC_CODEC_DUMP_STATS

  // initialize coding context
  _status = init(params);
  if (_status != Error::OK) {
    return _status;
  }

  // output buffer copy before writing the meshpart header
  ByteBuffer outputBuffer0 = outputBuffer;

  // encode meshpart header
  _status = encodeMeshpartHeader(_ctx->attributeMeshpartInfo(), sps, aps, outputBuffer, params);
  if (_status != Error::OK) {
    return _status;
  }

  const bool octahedralPred =
    params.predictionStrategy ==
      PredictionStrategy::UNITARY_OCTAHEDRAL_NORMAL_VECTOR;

  const int numCodedComponents =
    octahedralPred ? 2 : _ctx->componentsPerVector();

  // Whether some components of the residual may be marked as outliers and
  // encoded into a separate context.
  const bool hasOutlierResidualComponent =
    _ctx->attributeMeshpartInfo().prevHighOutlierResidual ||
    _ctx->attributeMeshpartInfo().sameHighOutlierResidual;

  int32_t restrictedOutlierResidualComponent = -2;
  if (_ctx->attributeMeshpartInfo().sameHighOutlierResidual) {
    restrictedOutlierResidualComponent = -1;
    if (!_amph.amph_same_high_outlier_last_comp_eligible)
      restrictedOutlierResidualComponent = numCodedComponents - 1;
  }

  // start entropy encoder
  _status = _ae.start(
    numCodedComponents, outputBuffer, hasOutlierResidualComponent,
    restrictedOutlierResidualComponent);
  if (_status != Error::OK) {
    return _status;
  }

  // encode meshpart
  _status = encodeMeshpart(geomCtx, geomReordering);
  if (_status != Error::OK) {
    return _status;
  }

  // stop entropy encoder
  _status = _ae.stop(outputBuffer);
  if (_status != Error::OK) {
    return _status;
  }

  const auto size = outputBuffer.size - outputBuffer0.size
    - HighLevelSyntaxWriter::unitHeaderSize();
  HighLevelSyntaxWriter::writeUnitLengthHeader(size, outputBuffer0);

  return Error::OK;
}

Error
AttributeEncoder::init(const AttributeEncodingParameters& params)
{
  auto ret = _reordering.init(_ctx->vectorCount());
  if (ret != Error::OK) {
    return ret;
  }

  // initialize predictor
  ret = _predictor->init(
    params.singlewayPredictionLog2UpdatePeriod,
    params.multiwayPredictionLog2UpdatePeriod,
    params.singlewayPredictorRunningWeightsLog2UpdatePeriod,
    params.multiwayPredictorRunningWeightsLog2UpdatePeriod,
    params.singlewayPredictorInitialWeightsPresent,
    params.singlewayPredictorInitialWeights,
    params.multiwayPredictorInitialWeightsPresent,
    params.multiwayPredictorInitialWeights);
  if (ret != Error::OK) {
    return ret;
  }

  if (params.prevHighOutlierResidual == 2) {
    if (_ctx->attributeType() == AttributeType::TEX_COORD) {
      _ctx->attributeMeshpartInfo().prevHighOutlierResidual =
        _ctx->geomCtx()->geometryMeshpartInfo().isSurfaceSamplingRegular;
    } else if (_ctx->attributeType() == AttributeType::NORMAL) {
      _ctx->attributeMeshpartInfo().prevHighOutlierResidual = true;
    } else {
      _ctx->attributeMeshpartInfo().prevHighOutlierResidual = false;
    }
  } else {
    _ctx->attributeMeshpartInfo().prevHighOutlierResidual =
      params.prevHighOutlierResidual;
  }

  if (params.sameHighOutlierResidual == 2) {
    if (_ctx->attributeType() == AttributeType::TEX_COORD) {
      _ctx->attributeMeshpartInfo().sameHighOutlierResidual =
        _ctx->geomCtx()->geometryMeshpartInfo().isSurfaceSamplingRegular;
    } else if (_ctx->attributeType() == AttributeType::NORMAL) {
      _ctx->attributeMeshpartInfo().sameHighOutlierResidual = true;

      // Z components of XYZ normal residuals are usually much smaller than X
      // and Y, so they will not be marked as large outliers when X or Y are
      // large.  NB: Does not apply to octahedral prediction residuals
      if (params.predictionStrategy != PredictionStrategy::UNITARY_OCTAHEDRAL_NORMAL_VECTOR)
        _amph.amph_same_high_outlier_last_comp_eligible = false;
    } else {
      _ctx->attributeMeshpartInfo().sameHighOutlierResidual = false;
    }
  } else {
    _ctx->attributeMeshpartInfo().sameHighOutlierResidual =
      params.sameHighOutlierResidual;
  }

  if (params.deltaCodeResidual == 2) {
    if (_ctx->attributeType() == AttributeType::TEX_COORD ||
        _ctx->attributeType() == AttributeType::NORMAL) {
      _ctx->attributeMeshpartInfo().deltaCodeResidual =
        _ctx->geomCtx()->geometryMeshpartInfo().isSurfaceSamplingRegular;
    } else {
      _ctx->attributeMeshpartInfo().deltaCodeResidual = false;
    }
  } else {
    _ctx->attributeMeshpartInfo().deltaCodeResidual = params.deltaCodeResidual;
  }

  ret = createTraverser(params);
  if (ret != Error::OK)
    return ret;
  if (_traverser) {
    const auto ret = _traverser->init(_ctx->vectorCount(), _ctx->componentsPerVector());
    if (ret != Error::OK) {
      return ret;
    }
  }

  if (params.predictionStrategy == PredictionStrategy::TEX_COORD_GEOMETRY_GUIDED) {
    _ctx->attributeMeshpartInfo().useTexCoordinatesPredictors = true;
  }
  return ret;
}

Error
AttributeEncoder::createTraverser(const AttributeEncodingParameters& params)
{
  switch (computeTraversalStrategy(params)) {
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

TraversalStrategy
AttributeEncoder::computeTraversalStrategy(const AttributeEncodingParameters& params) const
{
  TraversalStrategy traversalStrategy = params.traversalStrategy;
  if (traversalStrategy == TraversalStrategy::ADAPTIVE) {
    if (_ctx->attributeScope() == AttributeScope::VERTEX) {
      traversalStrategy = TraversalStrategy::GEOMETRY_DEFINED;
    } else if (_ctx->attributeScope() == AttributeScope::FACE) {
      traversalStrategy = TraversalStrategy::GEOMETRY_DEFINED;
    } else if (_ctx->attributeScope() == AttributeScope::CORNER) {
      if (_ctx->attributeType() == AttributeType::NORMAL) {
        traversalStrategy = TraversalStrategy::GEOMETRY_DEFINED;
      } else {
        traversalStrategy = TraversalStrategy::CONNECTIVITY_GUIDED;
      }
    }
  }

  return traversalStrategy;
}

AttributeIndicesCodingStrategy
AttributeEncoder::computeIndicesCodingStrategy(
    const AttributeEncodingParameters& params) const
{
  return params.indicesCodingStrategy;
}

Error
AttributeEncoder::check(
  const AttributeMeshpart& attributeMeshpart, const GeometryContext& geomCtx) const
{
  const auto& info = attributeMeshpart.info;
  const auto& geomInfo = geomCtx.geometryMeshpartInfo();
  if (info.meshpartId != geomInfo.meshpartId) {
    return Error::ATTRIBUTE_MESHPART_MESHPART_ID_MISMATCH;
  }

  if (info.meshpartId < 0 || info.meshpartId > MaxMeshpartId) {
    return Error::ATTRIBUTE_MESHPART_ID_OUT_OF_RANGE;
  }

  // certain sparse attributes are not required to have values
  int minVectorCount = !bool(info.indicesInterpretation);
  if (info.vectorCount < minVectorCount)
    return Error::ATTRIBUTE_MESHPART_VECTOR_COUNT_OUT_OF_RANGE;
  if (info.vectorCount > MaxAttributeMeshpartVectorCount)
    return Error::ATTRIBUTE_MESHPART_VECTOR_COUNT_OUT_OF_RANGE;

  const auto& buffers = attributeMeshpart.buffers;
  const auto& values = buffers.values;
  if (
      (info.vectorCount > 0 && values.data == nullptr) ||
      values.vectorCount < size_t(info.vectorCount)    ||
      values.dataType != DataType::Int32) {
    return Error::ATTRIBUTE_MESHPART_INVALID_VALUES_BUFFER;
  }

  const auto& indices = buffers.indices;
  if (info.sparse) {
    if (!info.explicitIndices) { // indices = [0 1 2 3 ... indexCount-1]

      if (indices.data != nullptr || indices.vectorCount) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }

    } else { // explicitly defined indices

      if (
        indices.data == nullptr || indices.vectorCount < size_t(info.indexCount)
        || indices.dataType != DataType::Int32) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }
    }
  } else if (info.scope == AttributeScope::VERTEX) {
    if (!info.explicitIndices) { // same indices as positions

      if (info.vectorCount != geomInfo.vertexCount) {
        return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_VECTOR_COUNT_MISMATCH;
      }

      if (indices.data != nullptr || indices.vectorCount) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }

    } else { // explicitly defined indices

      if (info.indexCount != geomInfo.vertexCount) {
        return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_INDEX_COUNT_MISMATCH;
      }

      if (
        indices.data == nullptr || indices.vectorCount < size_t(info.indexCount)
        || indices.dataType != DataType::Int32) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }

    }

  } else if (info.scope == AttributeScope::CORNER) {

    if (!info.explicitIndices) { // indices = [0 1 2 3 ... indexCount-1]

      if (info.vectorCount != geomInfo.indexCount) {
        return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_VECTOR_COUNT_MISMATCH;
      }

      if (indices.data != nullptr || indices.vectorCount) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }

    } else { // explicitly defined indices

      if (!geomInfo.connectivityRegularized &&
          info.indexCount != geomInfo.indexCount) {
        return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_INDEX_COUNT_MISMATCH;
      }

      if (
        indices.data == nullptr || indices.vectorCount < size_t(info.indexCount)
        || indices.dataType != DataType::Int32) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }
    }

  } else if (info.scope == AttributeScope::FACE) {
    
    if (!info.explicitIndices) { // indices = [0 1 2 3 ... indexCount-1]

      if (!geomInfo.connectivityRegularized &&
          info.vectorCount != geomInfo.faceCount) {
        return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_VECTOR_COUNT_MISMATCH;
      }

      if (indices.data != nullptr || indices.vectorCount) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }

    } else { // explicitly defined indices

      if (!geomInfo.connectivityRegularized &&
          info.indexCount != geomInfo.faceCount) {
        return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_INDEX_COUNT_MISMATCH;
      }

      if (
        indices.data == nullptr || indices.vectorCount < size_t(info.indexCount)
        || indices.dataType != DataType::Int32) {
        return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
      }
    }
  } else {
    return Error::ATTRIBUTE_MESHPART_UNEXPECTED_ATTRIBUTE_SCOPE;
  }

  return Error::OK;
}

Error
AttributeEncoder::check(
  const AttributeEncodingParameters& params,
  const AttributeMeshpartInfo& attributeMeshpartInfo) const
{
  do {
    using PS = PredictionStrategy;
    if (params.predictionStrategy == PS::LINEAR) break;
    if (params.predictionStrategy == PS::GEOMETRY_GUIDED) break;
    if (params.predictionStrategy == PS::UNITARY_NORMAL_VECTOR) {
      if (attributeMeshpartInfo.componentsPerVector == 3)
        break;
    }
    if (params.predictionStrategy == PS::UNITARY_OCTAHEDRAL_NORMAL_VECTOR) {
      if (attributeMeshpartInfo.componentsPerVector == 3)
        break;
    }
    if (params.predictionStrategy == PS::TEX_COORD_GEOMETRY_GUIDED)
      if (attributeMeshpartInfo.componentsPerVector == 2)
        break;

    return Error::ATTRIBUTE_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  } while (0);

  if ((attributeMeshpartInfo.explicitIndices ||
       attributeMeshpartInfo.deduplicatedValues) &&
      params.indicesCodingStrategy == AttributeIndicesCodingStrategy::SKIP) {
    return Error::ATTRIBUTE_MESHPART_INDICES_CODING_STRATEGY_NOT_ALLOWED;
  }

  return Error::OK;
}

ABox
AttributeEncoder::computeBoundingBox(
  const AttributeMeshpart& attributeMeshpart)
{
  ABox bbox;
  const auto& info = attributeMeshpart.info;
  const auto vectorCount = info.vectorCount;
  const auto componentsPerVector = info.componentsPerVector;
  const auto& values = attributeMeshpart.buffers.values;
  for (int32_t k = 0; k < MaxAttributeComponentCount; ++k) {
    bbox.max[k] = std::numeric_limits<int32_t>::lowest();
    bbox.min[k] = std::numeric_limits<int32_t>::max();
  }

  for (int32_t a = 0; a < vectorCount; ++a) {
    const auto att = values.vectorAtIndex<int32_t>(a);
    for (int32_t k = 0; k < componentsPerVector; ++k) {
      bbox.max[k] = std::max(bbox.max[k], att[k]);
      bbox.min[k] = std::min(bbox.min[k], att[k]);
    }
  }

  return bbox;
}

AVec
AttributeEncoder::computeRangeBits(
  const int32_t componentsPerVector, const ABox& bbox)
{
  AVec range = 0;

  for (int32_t k = 0; k < componentsPerVector; ++k) {
    const auto delta = int64_t(bbox.max[k]) - int64_t(bbox.min[k]);
    assert(delta >= 0);
    range[k] = xtd::bit_width(uint64_t(delta));
  }

  return range;
}

Error
AttributeEncoder::check(
  const AttributeMeshpart& attributeMeshpart,
  const GeometryContext& geomCtx,
  const ByteBuffer& outputBuffer,
  const AttributeEncodingParameters& params) const
{
  if (outputBuffer.data == nullptr) {
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;
  }

  const auto retCheckAttribute = check(attributeMeshpart, geomCtx);
  if (retCheckAttribute != Error::OK) {
    return retCheckAttribute;
  }

  const auto retCheckParams = check(params, attributeMeshpart.info);
  if (retCheckParams != Error::OK) {
    return retCheckParams;
  }

  return Error::OK;
}

Error
AttributeEncoder::encodeMeshpartHeader(
  const AttributeMeshpartInfo& info,
  const SequenceParameterSet& sps,
  const AttributeParameterSet& aps,
  ByteBuffer& outputBuffer,
  const AttributeEncodingParameters& params)
{
  const auto& origin = _ctx->attributeOrigin();
  AttributeIntraMeshpartHeader& amph = _amph;
  amph.amph_attr_parameter_set_id = 0;
  amph.amph_attribute_id = info.attributeId;
  amph.amph_frame_order_hint = info.frameOrderCount;
  amph.amph_meshpart_id = info.meshpartId;
  const auto componentsPerVector = info.componentsPerVector;
  amph.amph_origin.resize(componentsPerVector);
  int32_t originBits = 0;
  for (int32_t k = 0; k < componentsPerVector; ++k) {
    amph.amph_origin[k] = origin[k];
    originBits = std::max(originBits, xtd::signed_bit_width(origin[k]));
  }
  amph.amph_origin_bits = originBits;
  amph.amph_origin_log2_scale = 0;

  const auto& ampMaxVal = _ctx->valueMax();
  amph.amph_value_max.resize(componentsPerVector);
  for (int32_t k = 0; k < componentsPerVector; ++k) {
    amph.amph_value_max[k] = ampMaxVal[k];
  }
  const auto vectorCount = info.vectorCount;
  const auto outputVectorCount = info.outputVectorCount;
  amph.amph_num_vectors_bits_minus1 =
    xtd::bit_width(uint32_t(std::max(vectorCount, outputVectorCount))) - 1;
  amph.amph_num_vectors_minus1 = vectorCount - 1;
  amph.amph_output_num_vectors_minus1 = outputVectorCount - 1;
  amph.amph_reconstruct_explicit_indices = _ctx->hasExplicitIndices();
  amph.amph_deduplicated_values = _ctx->hasDeduplicatedValues();

  const auto maxIndexCount = std::max(
    info.indexCount,
    amph.amph_reconstruct_explicit_indices ? info.outputIndexCount : 0);

  amph.amph_num_indices_bits = xtd::bit_width(uint32_t(maxIndexCount));
  if (amph.amph_num_indices_bits) {
    amph.amph_num_indices_minus1 = info.indexCount - 1;
    amph.amph_indices_coding_strategy = int32_t(computeIndicesCodingStrategy(params));
  } else {
    amph.amph_num_indices_minus1 = -1;
    amph.amph_indices_coding_strategy = int32_t(AttributeIndicesCodingStrategy::SKIP);
  }
  amph.amph_output_num_indices_minus1 = info.outputIndexCount - 1;
  amph.amph_output_num_present = amph.amph_reconstruct_explicit_indices
    ? amph.amph_num_indices_minus1 != amph.amph_output_num_indices_minus1
    : amph.amph_num_vectors_minus1 != amph.amph_output_num_vectors_minus1;

  TraversalStrategy traveralStrategy = TraversalStrategy::GEOMETRY_DEFINED;
  if (_traverser) {
    traveralStrategy = _traverser->strategy();
  }
  amph.amph_sparse = info.sparse;
  amph.amph_traversal_strategy = int32_t(traveralStrategy);
  amph.amph_prediction_strategy = int32_t(params.predictionStrategy);
  amph.amph_singleway_prediction_log2_update_period =
    params.singlewayPredictionLog2UpdatePeriod;
  amph.amph_singleway_prediction_initial_weights_present =
    params.singlewayPredictorInitialWeightsPresent;
  if (amph.amph_singleway_prediction_initial_weights_present) {
    for (int32_t k = 0; k < 2; ++k) {
      amph.amph_singleway_prediction_initial_weights[k] =
        params.singlewayPredictorInitialWeights[k];
    }
  }
  amph.amph_multiway_prediction_log2_update_period =
    params.multiwayPredictionLog2UpdatePeriod;
  amph.amph_multiway_prediction_initial_weights_present =
    params.multiwayPredictorInitialWeightsPresent;
  if (amph.amph_multiway_prediction_initial_weights_present) {
    for (int32_t k = 0; k < 2; ++k) {
      amph.amph_multiway_prediction_initial_weights[k] =
        params.multiwayPredictorInitialWeights[k];
    }
  }
  amph.amph_prev_high_outlier_residual = info.prevHighOutlierResidual;
  amph.amph_same_high_outlier_residual = info.sameHighOutlierResidual;
  amph.amph_delta_code_residual = info.deltaCodeResidual;
  HighLevelSyntaxWriter hlsWriter;
  return hlsWriter.writeAttributeMeshpartHeader(sps, aps, amph, outputBuffer);
}


Error
AttributeEncoder::encodeAttributeValues(
  const GeometryReorderingInfo& geomReordering)
{
  for (int firstComponent = 0; firstComponent < _ctx->componentsPerVector();
       firstComponent += MaxAttributeCodedComponentCount) {
    int numComponents = std::min(
      MaxAttributeCodedComponentCount,
      _ctx->componentsPerVector() - firstComponent);
    auto ret = _predictor->start(firstComponent, numComponents);
    if (ret != Error::OK) {
      return ret;
    }

    ret = _ae.startSubVec(firstComponent, numComponents);
    if (ret != Error::OK) {
      return ret;
    }

    ret = _ctx->initState();
    if (ret != Error::OK) {
      return ret;
    }

    _log << "attribute values\n";

    ret = _traverser ? encodeAttributeValuesWithTraverser(geomReordering)
                     : encodeAttributeValuesWithoutTraverser(geomReordering);
    if (ret != Error::OK) {
      return ret;
    }
  }
  return Error::OK;
}

Error
AttributeEncoder::encodeAttributeValuesWithoutTraverser(
  const GeometryReorderingInfo& geomReordering)
{
  const auto attributeCount = _ctx->vectorCount();
  const auto& iamap = _reordering.inverseMap();
  auto& status = _ctx->status();
  for (int32_t a = 0; a < attributeCount; ++a) {
    const auto attrIndex = iamap[a];
    encodeAttribute(attrIndex, geomReordering);
    status[attrIndex] = true;
  }
  return Error::OK;
}

Error
AttributeEncoder::encodeAttributeValuesWithTraverser(
  const GeometryReorderingInfo& geomReordering)
{
  const auto& vindices = _ctx->geometeryIndices();
  const auto& positions = _ctx->positions();
  const auto& cornerTable = _ctx->cornerTable();
  const auto attributeCount = _ctx->vectorCount();
  const auto& facesStartIndices = _ctx->facesStartIndices();
  const auto& ifmap = geomReordering.inverseFaceMap();
  const auto& iamap = _reordering.inverseMap();
  const auto& adjacentCorners = cornerTable.adjacentCorners();
  const auto& attributeCornerTableIndices = _ctx->attributeCornerTableIndices();
  auto& status = _ctx->status();
  std::vector<int32_t> faceStates(
    _ctx->faceCount(), STATE_UNPROCESSED);
  std::vector<int32_t> newAttributeIndices;
  int32_t attributeCounter = 0;
  for (int32_t a = 0; attributeCounter < attributeCount; ++a) {
    const auto attrIndex = iamap[a];
    if (!status[attrIndex]) {
      ++attributeCounter;
      encodeAttribute(attrIndex, geomReordering);
      status[attrIndex] = true;
      _traverser->insertAttributeInPriorityQueue(attrIndex);

      while (!_traverser->isPriorityQueueEmpty()
             && attributeCounter < attributeCount) {
        const auto pivotAttrIndex = _traverser->nextPivot();
        const auto neighborCount =
          cornerTable.adjacentCornerCount(pivotAttrIndex);

        _log << "\t pivot " << _reordering.map()[pivotAttrIndex]
             << " [" << neighborCount << "]\n";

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
          while (cornerIndex >= 0)  {
            const int32_t originalFaceIndex = cornerTable.faceIndex(cornerIndex);
            if (faceStates[originalFaceIndex] != STATE_UNPROCESSED) {
              if (originalFaceIndex != lastFaceIndex) {
                // We reached a new processed face. Terminate the loop.
                break;
              }
            } else {
              faceStates[originalFaceIndex] = STATE_PROCESSED;

              const int32_t faceIndex = ifmap[originalFaceIndex];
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
            lastFaceIndex = originalFaceIndex;

            --remainingNeighborCounter;
            cornerIndex = cornerTable.swingRight(cornerIndex);
          }
        }

        _log << "\t newAttributes\n";
        for (const auto newAttrIndex : newAttributeIndices) {
          _log << "\t\t " << _reordering.map()[newAttrIndex] << '\n';

          if (status[newAttrIndex]) {
            _traverser->updateAttributeInPriorityQueue(newAttrIndex);
          } else {
            ++attributeCounter;
            encodeAttribute(newAttrIndex, geomReordering);
            status[newAttrIndex] = true;
            _traverser->insertAttributeInPriorityQueue(newAttrIndex);
          }
        }
      }
    }
  }
  return Error::OK;
}


void
AttributeEncoder::encodeAttribute(
  const int32_t attrIndex,
  const GeometryReorderingInfo& geomReordering)
{
  AttributePredictorSet predSet;
  ASubVec residual(0);
  const auto attType = _ctx->attributeType();
  const auto predConfig = _predictor->computePredictors(attrIndex, predSet);
  for (int32_t p = 0; p < predSet.count; ++p) {
    _predictor->clampPrediction(predSet.preds[p]);
  }

  if (_predictor->shouldUpdatePredictionWeights(predConfig)) {
    const auto predWeightsRes = _predictor->updatePredictionWeights(predConfig);
    if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
      _ae.encodeMultiwayPredictionWeights(predWeightsRes);
    } else if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
      _ae.encodeSinglewayPredictionWeights(predWeightsRes);
    }
  }
  const auto& attributes = _ctx->attributes();
  const auto activeComponentsPerVector =
    _predictor->activeComponentsPerVector();
  const auto& info = _ctx->attributeMeshpartInfo();
  auto& accurateResidualHistory = _ctx->accurateResidualHistory();
  const auto* const attribute =
    attributes.data() + attrIndex * _ctx->componentsPerVector();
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
      for (int i = 0; i < _ae.codedComponents(); i++) {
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
      computeExpectedValue(accurateResidualHistory, _ae.codedComponents());
  }

  const auto subDimStart = _predictor->firstDim();
  const auto directBits = _ctx->directBits().data() + subDimStart;
  int32_t predIndex = 0;
  if (predSet.count > 1) {  // choose predictor leading to the lowest bitrate
    auto minBits = std::numeric_limits<int32_t>::max();
    for (int32_t p = 0; p < predSet.count; ++p) {
      const auto& pred = predSet.preds[p];
      const bool residualIsAttribute =
        _predictor->computeResidual(attribute, pred, residual);
      auto bits = _ae.estimatePredictorIndexBits(p, ctxIndex);
      if (residualIsAttribute) {
        bits += _ae.estimateAttributeBits(residual.data(), directBits);
      } else {
        bits += _ae.estimateResidualBits(
          residual - expectedResidual, ctxIndex, outliers.data());
      }
      if (bits < minBits) {
        minBits = bits;
        predIndex = p;
      }
    }
    _ae.encodePredictorIndex(predIndex, ctxIndex);
  }

  // NB: decoders clamp the reconstructed attribute.  This encoder doesn't
  // generate values that would be clamped.
  const auto& pred = predSet.preds[predIndex];
  const bool residualIsAttribute =
    _predictor->computeResidual(attribute, pred, residual);
  if (residualIsAttribute) {
    _ae.encodeAttribute(residual.data(), directBits);
  } else {
    _ae.encodeResidual(residual - expectedResidual, ctxIndex, outliers.data());
  }

  if (predConfig == PredictionConfig::ZERO_NEIGHBORS) {  // new CC
    _predictor->addToPredictorsCache(attrIndex);
  }
  bool updatePredCosts = false;
  if (predConfig == PredictionConfig::THREE_NEIGHBORS) {
    updatePredCosts = predIndex == bool(predSet.predInfo);
  } else if (predConfig == PredictionConfig::SIX_NEIGHBORS) {
    if (attType == AttributeType::TEX_COORD) {
      updatePredCosts = true;
    } else if (attType == AttributeType::NORMAL) {
      updatePredCosts = predIndex == bool(predSet.predInfo);
    }
  }
  _predictor->updatePredictionCosts(attrIndex, predConfig, updatePredCosts);
  if (predSet.isAccurate) {
    accurateResidualHistory.push(residual);
  }
#if PMC_CODEC_DUMP_STATS
  ++_freqs[int32_t(predConfig)][predIndex];
#endif  // defined(PMC_CODEC_DUMP_STATS)

  if (1) {
    const auto& vmap = geomReordering.vertexMap();
    const auto& amap = _reordering.map();
    _log << "attribute " << amap[attrIndex] << '\n';
    _log << "\t attr = ";
    for (int32_t k = 0; k < activeComponentsPerVector; ++k) {
      _log << attribute[k + _predictor->firstDim()] << " ";
    }
    _log << '\n';
    _log << "\t res = ";
    const auto residualSize = _ae.codedComponents();
    for (int32_t k = 0; k < residualSize; ++k) {
      _log << residual[k] << " ";
    }
    _log << '\n';
    if (pred.has_value()) {
      _log << "\t pred = ";
      for (int32_t k = 0; k < _ae.codedComponents(); ++k) {
        _log << pred.value()[k] << " ";
      }
    }
    _log << "\t predIndex = " << predIndex << '\n';
    AttributePredictionInfo pinfo;
    _ctx->predictionNeighborhoodInfo(attrIndex, pinfo);
    auto vp0 = pinfo.neighbs[0].gpred;
    auto vp1 = pinfo.neighbs[1].gpred;
    for (int k = 0; k < 3; ++k) {
      vp0[k] = vp0[k] == -1 ? -1 : vmap[vp0[k]];
      vp1[k] = vp1[k] == -1 ? -1 : vmap[vp1[k]];
    }
    auto ap0 = pinfo.neighbs[0].apred;
    auto ap1 = pinfo.neighbs[1].apred;
    for (int k = 0; k < 3; ++k) {
      ap0[k] = ap0[k] == -1 ? -1 : amap[ap0[k]];
      ap1[k] = ap1[k] == -1 ? -1 : amap[ap1[k]];
    }
    _log << "\t vpred0 = " << vp0 << '\n';
    _log << "\t vpred1 = " << vp1 << '\n';
    _log << "\t apred0 = " << ap0 << '\n';
    _log << "\t apred1 = " << ap1 << '\n';
    _log << "\t ctxIndex = " << ctxIndex << '\n';
    _log.flush();
  }
}

}  // namespace pmc
