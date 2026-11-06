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

#include <lib/private/geometry/pmGeometryEncoder.hpp>
#include <lib/private/geometry/pmGeometryDeduplicator.hpp>
#include <lib/private/geometry/pmGeometrySlicePolygonFanEncoder.hpp>
#include <lib/private/shared/pmCornerConnectivityEncoder.hpp>
#include <lib/private/pmConnectivityRegularizer.hpp>
#include <lib/private/pmMath.hpp>
#include <lib/private/xtd/bit.hpp>
#include <algorithm>
#include <unordered_map>
#include <map>

namespace pmc {

size_t
GeometryEncoder::estimateMaxEncodedSize(
  const GeometryMeshpart& geometry, const GeometryEncodingParameters&)
{
  const auto& info = geometry.info;
  const auto estimatedHeadersByteCount = 1024;
  const auto estimatedPositionsByteCount =
    3 * sizeof(int32_t) * info.vertexCount;
  const auto estimatedFaceDegreesByteCount =
    sizeof(int32_t) * info.faceCount;
  const auto estimatedIndicesByteCount = sizeof(int32_t) * info.indexCount;
  return size_t(
    estimatedHeadersByteCount + estimatedPositionsByteCount
    + estimatedFaceDegreesByteCount + estimatedIndicesByteCount);
}

Error
GeometryEncoder::encode(
  const SequenceParameterSet& sps,
  const GeometryParameterSet& gps,
  const GeometryMeshpart& geometryMeshpart,
  ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params)
{
  // check inputs
  _status = check(geometryMeshpart, outputBuffer, params);
  if (_status != Error::OK) {
    return _status;
  }

  GBox bbox = computeBoundingBox(geometryMeshpart);
  GVec rangeBits = computeRange(bbox);

  // NB: values are not requred to be in the range [0,2^bitdepth),
  // just that the range is within 2^bitdepth.
  for (int32_t k = 0; k < 3; ++k) {
    if (rangeBits[k] > MaxGeometryMeshpartRangeLog2)
      return Error::GEOMETRY_MESHPART_COORDINATES_OUT_OF_RANGE;
  }

  // initialize geometry context
  GVec valueMax = bbox.max - bbox.min;
  _status = _ctx.init(geometryMeshpart, bbox.min, valueMax);
  if (_status != Error::OK) {
    return _status;
  }

  // In case of adaptive decision to snap geometry prediction to surface plane,
  // the dedicion is based on statistics collected in connectivity regularizer.
  ConnectivityRegularizer::SurfaceStats stats;
  ConnectivityRegularizer::SurfaceStats* const statsPtr =
      params.predictionSnapToPlane == 2 ? &stats : nullptr;

  // Connectivity regularization updates vertex indices and is therefore done
  // before computation of adjacency information.
  _status = ConnectivityRegularizer::doRegularization(
    params.connReg, geometryMeshpart, _ctx, statsPtr);
  if (_status != Error::OK) {
    return _status;
  }

  // Decide whether to snap geometry prediction to surface plane.
  auto& info = _ctx.geometryMeshpartInfo();
  info.predictionSnapToPlane = decidePredictionSnapToPlane(params, stats);

  info.isSurfaceSamplingRegular =
    stats.regularity > params.predictionSnapToPlaneMaxRegularity;
  info.prevHighOutlierResidual = (params.prevHighOutlierResidual == 2)
    ? info.isSurfaceSamplingRegular
    : params.prevHighOutlierResidual;
  info.sameHighOutlierResidual = (params.sameHighOutlierResidual == 2)
    ? info.isSurfaceSamplingRegular
    : params.sameHighOutlierResidual;
  info.deltaCodeResidual = (params.deltaCodeResidual == 2)
    ? info.isSurfaceSamplingRegular
    : params.deltaCodeResidual;

  // The residual outlier context is used for encoding either the snapped
  // component (smaller values) or the high outlier components (larger values)
  // based on the previous residual, but not both.
  assert(!(info.predictionSnapToPlane && info.prevHighOutlierResidual));

  if (params.deduplicateVertices) {
    GeometryDeduplicator::deduplicatePositions(geometryMeshpart, _ctx);
  }

  // compute adjacency information
  _status = computeVertexToFaceMap(_ctx);
  if (_status != Error::OK) {
    return _status;
  }

  // analyze geometry
  _status = analyzeGeometry(_ctx, _encCtx, _stats);
  if (_status != Error::OK) {
    return _status;
  }

#if PMC_CODEC_DUMP_STATS
  std::cout << "Geometry stats\n";
  std::cout << "\t Vertex count " << _ctx.vertexCount() << '\n';
  std::cout << "\t Face count " << _ctx.faceCount() << '\n';
  std::cout << "\t Index count " << _ctx.indexCount() << '\n';
  std::cout << "\t Connected Component count " << _stats.ccCount() << '\n';
#endif  // PMC_CODEC_DUMP_STATS

  _status = divideMeshpartToSlices(params);
  if (_status != Error::OK) {
    return _status;
  }

  // initialize encoder
  _status = init(geometryMeshpart, params);
  if (_status != Error::OK) {
    return _status;
  }

  // output buffer copy before writing the meshpart header
  ByteBuffer outputBuffer0 = outputBuffer;

  // encode meshpart header
  GeometryIntraMeshpartHeader gmph;
  _status = encodeMeshpartHeader(sps, gps, gmph, outputBuffer, params);
  if (_status != Error::OK) {
    return _status;
  }

  // encode meshpart
  SliceSizeTable sliceSizes;
  _status = encodeMeshpart(sps, gmph, sliceSizes, outputBuffer, params);
  if (_status != Error::OK) {
    return _status;
  }

  // in case the geometry is deduplicated, encode connectivity of the original geometry
  if (_ctx.hasDeduplicatedGeometry()) {
    encodeDeduplicatedGeometryConnectivity(outputBuffer);
    _ctx.revertDeduplicatedGeometry();
  }

  // Optional table of slice sizes
  HighLevelSyntaxWriter::writeSliceSizeTable(gmph, sliceSizes, outputBuffer);

  const auto size = outputBuffer.size - outputBuffer0.size
    - HighLevelSyntaxWriter::unitHeaderSize();
  HighLevelSyntaxWriter::writeUnitLengthHeader(size, outputBuffer0);

  _status = updateGeometryContext(_reordering, _ctx);
  if (_status != Error::OK) {
    return _status;
  }

  // update geometry re-ordering information
  _status = updateGeometryReordering(_ctx, _reordering);

  return _status;
}

bool
GeometryEncoder::decidePredictionSnapToPlane(
  const GeometryEncodingParameters& params,
  const ConnectivityRegularizer::SurfaceStats& stats) {
  if (params.predictionSnapToPlane != 2) {
    // Force enable or disable snapping of prediction to plane.
    return params.predictionSnapToPlane == 1;
  }

  // Make adaptive decision based on surface statistics. Geometry predictions
  // are snapped to plane for meshes with low surface regularity and sharpness
  // that are inside of an ellipse with given parameters.
  const int64_t maxSh = params.predictionSnapToPlaneMaxSharpness;
  const int64_t maxRe = params.predictionSnapToPlaneMaxRegularity;
  const int64_t maxSh2 = maxSh * maxSh;
  const int64_t maxRe2 = maxRe * maxRe;
  const int64_t sh = stats.sharpness;
  const int64_t re = stats.regularity;
  const int64_t sh2 = sh * sh;
  const int64_t re2 = re * re;
  const bool inside = maxSh2 * re2 + maxRe2 * sh2 <= maxSh2 * maxRe2;
  return inside;
}

Error
GeometryEncoder::encodeDeduplicatedGeometryConnectivity(ByteBuffer& outputBuffer)
{
  // Rotate the original faces to match connectivity that will be seen by the decoder.
  _ctx.applyFaceIndicesRotations(_reordering.faceIndicesRotations(), _ctx.regularizedIndices());

  _ctx.cornerTableDedup().init(
    _ctx.indices(), _ctx.facesStartIndices(), &_reordering.inverseFaceMap(),
    _ctx.codedVertexCount());

  // Encode connectivity of the original indices on top of the deduplicated indices.
  CornerConnectivityCornerBasedEncoder connectivityEncoder(
    _ctx.regularizedIndices(), _ctx.reconVertexCount(), false);
  ReorderingInfo vertexReordering;
  vertexReordering.init(_ctx.reconVertexCount());

  ArithmeticEncoder ae;
  ae.setBuffer(
    uint32_t(outputBuffer.capacity - outputBuffer.size),
    outputBuffer.data + outputBuffer.size);
  ae.start();
  IndicesArithmeticEncoder enc(ae);
  enc.ctx().init();
  connectivityEncoder.encode(_ctx, true, _reordering, vertexReordering, enc);
  const auto acBitstreamSizeInBytes = ae.stop();
  _status = ae.status();
  if (_status != Error::OK) {
    return _status;
  }
  outputBuffer.size += acBitstreamSizeInBytes;

  _reordering.vertexMap() = std::move(vertexReordering.map());
  _reordering.inverseVertexMap() = std::move(vertexReordering.inverseMap());
  return Error::OK;
}

Error
GeometryEncoder::computeGeometryBuffersAfterDecoding(
  GeometryMeshpartBuffers& buffers)
{
  const auto hasConnReg = _ctx.connectivityRegularized();
  const auto vertexCount = _ctx.reconVertexCount();
  const auto faceCount = _ctx.reconFaceCount();
  const auto indexCount = _ctx.reconIndexCount();
  const auto status = checkGeometryMeshpartBuffers(
    buffers, size_t(vertexCount), size_t(faceCount), size_t(indexCount));
  if (status != Error::OK) {
    return status;
  }

  const auto& vmap = _reordering.vertexMap();
  const auto& positions = _ctx.positions();
  const auto pos0 = _ctx.geometryOrigin();
  auto& reorderedPositions = buffers.positions;
  for (int32_t vindex = 0; vindex < vertexCount; ++vindex) {
    const auto pos = pos0 + positions[vindex];
    auto outPos = reorderedPositions.vectorAtIndex<int32_t>(vmap[vindex]);
    outPos[0] = pos[0];
    outPos[1] = pos[1];
    outPos[2] = pos[2];
  }

  if (hasConnReg) {
    _reordering.computeFaceReorderingConnReg(_ctx);
  }

  const auto& fmap =
    hasConnReg ? _reordering.faceMapCR() : _reordering.faceMap();
  const auto& facesStartIndices =
    hasConnReg ? _ctx.originalFacesStartIndices() : _ctx.facesStartIndices();
  auto& reorderedFaceDegrees = buffers.faceDegrees;
  for (int32_t findex0 = 0; findex0 < faceCount; ++findex0) {
    const auto faceDegree =
      facesStartIndices[findex0 + 1] - facesStartIndices[findex0];
    reorderedFaceDegrees.vectorAtIndex<int32_t>(fmap[findex0])[0] =
      faceDegree;
  }

  const auto& ifmap =
    hasConnReg ? _reordering.inverseFaceMapCR() : _reordering.inverseFaceMap();
  const auto& indices =
    hasConnReg ? _ctx.originalIndices() : _ctx.indices();
  auto& reorderedIndices = buffers.indices;
  for (int32_t findex1 = 0, i = 0; findex1 < faceCount; ++findex1) {
    const auto findex0 = ifmap[findex1];
    const auto k0 = facesStartIndices[findex0];
    const auto k1 = facesStartIndices[findex0 + 1];
    for (int32_t k = k0; k < k1; ++k) {
      reorderedIndices.vectorAtIndex<int32_t>(i++)[0] = vmap[indices[k]];
    }
  }
  return Error::OK;
}

Error
GeometryEncoder::check(const GeometryEncodingParameters& params) const
{
  if (params.predictionStrategy != PredictionStrategy::LINEAR) {
    return Error::GEOMETRY_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  }
  return Error::OK;
}

Error
GeometryEncoder::check(const GeometryMeshpart& geometry) const
{
  const auto& info = geometry.info;
  if (info.meshpartId < 0 || info.meshpartId > MaxMeshpartId) {
    return Error::GEOMETRY_MESHPART_ID_OUT_OF_RANGE;
  }

  if (info.vertexCount < 0 || info.vertexCount > MaxGeometryMeshpartVertexCount) {
    return Error::GEOMETRY_MESHPART_VERTEX_COUNT_OUT_OF_RANGE;
  }

  if (info.faceCount < 0 || info.faceCount > MaxGeometryMeshpartFaceCount) {
    return Error::GEOMETRY_MESHPART_FACE_COUNT_OUT_OF_RANGE;
  }

  if (
    info.indexCount < 0 || info.indexCount > MaxGeometryMeshpartIndexCount
    || info.indexCount < 3 * info.faceCount) {
    return Error::GEOMETRY_MESHPART_INDEX_COUNT_OUT_OF_RANGE;
  }

  const auto& buffers = geometry.buffers;
  const auto& positions = buffers.positions;
  if (
    positions.data == nullptr
    || positions.vectorCount < size_t(info.vertexCount)
    || positions.componentsPerVector != 3
    || positions.dataType != DataType::Int32) {
    return Error::GEOMETRY_MESHPART_INVALID_POSITIONS_BUFFER;
  }
  const auto& indices = buffers.indices;
  if (
    indices.data == nullptr || indices.vectorCount < size_t(info.indexCount)
    || indices.componentsPerVector != 1
    || positions.dataType != DataType::Int32) {
    return Error::GEOMETRY_MESHPART_INVALID_INDICES_BUFFER;
  }
  const auto& faceDegrees = buffers.faceDegrees;
  if (
    faceDegrees.data == nullptr
    || faceDegrees.vectorCount < size_t(info.faceCount)
    || faceDegrees.componentsPerVector != 1
    || positions.dataType != DataType::Int32) {
    return Error::GEOMETRY_MESHPART_INVALID_FACE_INDEX_COUNTS_BUFFER;
  }

  int32_t minFaceDegree = 3;
  int32_t maxFaceDegree = MaxFaceDegree - 1;
  if (info.faceType == MeshFaceType::TRIANGULAR) {
    maxFaceDegree = 3;
  } else if (info.faceType == MeshFaceType::QUADRILATERAL) {
    minFaceDegree = maxFaceDegree = 4;
  } else if (info.faceType == MeshFaceType::TRIANGULAR_QUADRILATERAL) {
    maxFaceDegree = 4;
  }

  int32_t indexCounter = 0;
  for (int32_t f = 0; f < info.faceCount; ++f) {
    const auto faceDegree = faceDegrees.vectorAtIndex<int32_t>(f)[0];
    if (
      faceDegree < minFaceDegree
      || faceDegree > maxFaceDegree) {
      return Error::GEOMETRY_MESHPART_FACE_VERTEX_COUNT_OUT_OF_RANGE;
    }
    indexCounter += faceDegree;
  }
  if (indexCounter != info.indexCount) {
    return Error::GEOMETRY_MESHPART_UNEXPECTED_INDEX_COUNT;
  }

  const int32_t vertexCount = info.vertexCount;
  for (int32_t i = 0; i < info.indexCount; ++i) {
    const auto index = indices.vectorAtIndex<int32_t>(i)[0];
    if (index < 0 || index >= vertexCount) {
      return Error::GEOMETRY_MESHPART_UNEXPECTED_INDEX_VALUE;
    }
  }
  return Error::OK;
}

Error
GeometryEncoder::check(
  const GeometryMeshpart& geometry,
  const ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params) const
{
  if (outputBuffer.data == nullptr) {
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;
  }

  const auto retCheckGeometry = check(geometry);
  if (retCheckGeometry != Error::OK) {
    return retCheckGeometry;
  }

  const auto retCheckParams = check(params);
  if (retCheckParams != Error::OK) {
    return retCheckParams;
  }

  return Error::OK;
}

Error
GeometryEncoder::init(
  const GeometryMeshpart& geometry, const GeometryEncodingParameters& params)
{
  const auto& meshpartInfo = _ctx.geometryMeshpartInfo();
  _encCtx.sliceInfo.meshpartId = meshpartInfo.meshpartId;

  auto status = _encCtx.init();
  if (status != Error::OK) {
    return status;
  }

  if (params.deduplicateVerticesSimple) {
    status = checkDuplicatedPositions(geometry);
    if (status != Error::OK) {
      return status;
    }
  }

  // initialize sorter
  switch (params.sortingStrategy) {
    case SortingStrategy::SKIP:
      _sorter = std::make_unique<GeometrySkipSorter>(_ctx);
      break;

    case SortingStrategy::MORTON:
      _sorter = std::make_unique<GeometryMortonSorter>(_ctx);
      break;

    case SortingStrategy::ADAPTIVE:
      if (_ctx.codedVertexCount() / _stats.ccCount() > 32) {
        _sorter = std::make_unique<GeometrySkipSorter>(_ctx);
      } else {
        _sorter = std::make_unique<GeometryMortonSorter>(_ctx);
      }
      break;

    default: return Error::GEOMETRY_MESHPART_SORTING_MODE_NOT_SUPPORTED;
  }

  // initialize geometry sorter
  status = _sorter->init();
  if (status != Error::OK) {
    return status;
  }

  // initialize geometry re-ordering information
  return _reordering.init(
    _ctx.codedVertexCount(), _ctx.codedFaceCount(), _ctx.codedIndexCount());
}

Error
GeometryEncoder::encodeMeshpartHeader(
  const SequenceParameterSet& sps,
  const GeometryParameterSet& gps,
  GeometryIntraMeshpartHeader& gmph,
  ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params) const
{
  const auto& info = _ctx.geometryMeshpartInfo();
  gmph.gmph_num_slices_minus1 = _encCtx.sliceCount() - 1;
  gmph.gmph_seq_parameter_set_id = 0;
  gmph.gmph_geom_parameter_set_id = 0;
  gmph.gmph_meshpart_id = info.meshpartId;
  gmph.gmph_frame_order_hint = info.frameOrderCount;

  const auto& origin = _ctx.geometryOrigin();
  for (int32_t k = 0; k < 3; ++k) {
    gmph.gmph_origin[k] = origin[k];
  }
  constexpr auto sbw = xtd::signed_bit_width<decltype(origin[0])>;
  gmph.gmph_origin_log2_scale = 0;
  gmph.gmph_origin_bits =
      std::max({sbw(origin[0]), sbw(origin[1]), sbw(origin[2])});

  const auto& gmpMaxVal = _ctx.valueMax();
  for (int32_t k = 0; k < 3; ++k) {
    gmph.gmph_value_max[k] = gmpMaxVal[k];
  }

  const auto maxPrimitiveCount = 
    std::max(_ctx.reconVertexCount(), _ctx.reconFaceCount());
  gmph.gmph_num_primitive_bits_minus1 =
    xtd::bit_width(uint32_t(maxPrimitiveCount)) - 1;

  const auto predNumOutIdx = 3 * _ctx.reconFaceCount();
  gmph.gmph_num_output_vertices_minus1 = _ctx.reconVertexCount() - 1;
  gmph.gmph_num_output_faces = _ctx.reconFaceCount();
  gmph.gmph_num_output_indices_delta = _ctx.reconIndexCount() - predNumOutIdx;

  gmph.gmph_face_type = int32_t(info.faceType);
  const auto minFaceDegree = 3 + (info.faceType == MeshFaceType::QUADRILATERAL);

  const auto predNumIdx = minFaceDegree * _ctx.codedFaceCount();
  gmph.gmph_num_vertices_minus1 = _ctx.codedVertexCount() - 1;
  gmph.gmph_num_faces = _ctx.codedFaceCount();
  gmph.gmph_num_indices_delta = _ctx.codedIndexCount() - predNumIdx;

  gmph.gmph_prediction_strategy = int32_t(params.predictionStrategy);
  gmph.gmph_singleway_prediction_log2_update_period =
    params.singlewayPredictionLog2UpdatePeriod;
  gmph.gmph_singleway_prediction_initial_weights_present =
    params.singlewayPredictorInitialWeightsPresent;
  if (gmph.gmph_singleway_prediction_initial_weights_present) {
    for (int32_t k = 0; k < 2; ++k) {
      gmph.gmph_singleway_prediction_initial_weights[k] = 
        params.singlewayPredictorInitialWeights[k];
    }
  }
  gmph.gmph_multiway_prediction_log2_update_period =
    params.multiwayPredictionLog2UpdatePeriod;
  gmph.gmph_multiway_prediction_initial_weights_present =
    params.multiwayPredictorInitialWeightsPresent;
  if (gmph.gmph_multiway_prediction_initial_weights_present) {
    for (int32_t k = 0; k < 2; ++k) {
      gmph.gmph_multiway_prediction_initial_weights[k] = 
        params.multiwayPredictorInitialWeights[k];
    }
  }

  // entropy coding
  const bool triangularMeshPart = info.faceType == MeshFaceType::TRIANGULAR;
  gmph.gmph_group_context_mode =
    !(params.groupCtx == 0 || params.groupCtx == 2 && triangularMeshPart);
  gmph.gmph_flip_sign_mode =
    !(params.flipSign == 0 || params.flipSign == 2 && triangularMeshPart);

  gmph.gmph_connectivity_regularized = _ctx.connectivityRegularized();
  gmph.gmph_deduplicated_values = info.deduplicatedValues;
  gmph.gmph_prediction_snap_to_plane = info.predictionSnapToPlane;
  gmph.gmph_prev_high_outlier_residual = info.prevHighOutlierResidual;
  assert(!(info.predictionSnapToPlane && info.prevHighOutlierResidual));
  gmph.gmph_same_high_outlier_residual = info.sameHighOutlierResidual;
  gmph.gmph_delta_code_residual = info.deltaCodeResidual;

  gmph.gmph_deduplicated_vertices = _ctx.hasDeduplicatedGeometry();

  HighLevelSyntaxWriter hlsWriter;
  return hlsWriter.writeGeometryMeshpartHeader(sps, gps, gmph, outputBuffer);
}

Error
GeometryEncoder::encodeMeshpart(
  const SequenceParameterSet& sps,
  const GeometryIntraMeshpartHeader& gmph,
  SliceSizeTable& sliceSizes,
  ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params)
{
  auto& sliceCounter = _encCtx.sliceCounter;
  const auto sliceCount = _encCtx.sliceCount();
  GeometryEncodingParameters paramsTmp = params;

  for (; sliceCounter < sliceCount; ++sliceCounter) {
    updateEncCtx();  // updates sliceInfo
    std::unique_ptr<GeometrySliceBaseEncoder> sliceEncoder;
    if (
      _encCtx.sliceAdaptiveStrategies[sliceCounter].indicesCodingStrategy
      == GeometryIndicesCodingStrategy::POLYGON_FAN) {
      sliceEncoder = std::make_unique<GeometrySlicePolygonFanEncoder>(
        _ctx, _encCtx, _reordering, *_sorter, _stats);
    }
    const bool triangularMeshSlice =
      _encCtx.sliceInfo.faceType == MeshFaceType::TRIANGULAR;

    paramsTmp.groupCtx =
      !(params.groupCtx == 0 || params.groupCtx == 2 && triangularMeshSlice);
    paramsTmp.flipSign =
      !(params.flipSign == 0 || params.flipSign == 2 && triangularMeshSlice);

    paramsTmp.traversalStrategy =
      _encCtx.sliceAdaptiveStrategies[sliceCounter].traversalStrategy;

    const auto slicePos =  outputBuffer.size;
    sliceEncoder->encode(sps, gmph, outputBuffer, paramsTmp);
    sliceSizes.slice_size.push_back(outputBuffer.size - slicePos);
  }

  return Error::OK;
}

Error
GeometryEncoder::updateEncCtx()
{
  _encCtx.sliceInitVertices.push_back(_encCtx.vertexCounter);
  _encCtx.sliceInitFaces.push_back(_encCtx.faceCounter);
  auto& sliceInfo = _encCtx.sliceInfo;
  const auto& sliceCounter = _encCtx.sliceCounter;
  // Slices of repeated CCs are always in the front.
  sliceInfo.repeatedConnectedComponents = 
    sliceCounter < _stats.repeatedCCsliceCount();
  sliceInfo.connectivityRegularized = _ctx.connectivityRegularized();

  sliceInfo.ccCount = 0;
  sliceInfo.vertexCount = 0;
  sliceInfo.faceCount = 0;
  sliceInfo.indexCount = 0;
  int32_t minFaceDegree = INT32_MAX;
  int32_t maxFaceDegree = 0;
  int32_t faceDegreeModeHistogram[8] = {0};
  int32_t vertexDegreeModeHistogram[16] = {0};
  const auto meshFaceTypeInt = int32_t(_ctx.meshFaceType());
  const auto ccCount = _stats.ccCount();
  for (int32_t ccIndex = 0; ccIndex < ccCount; ++ccIndex) {
    if (_encCtx.ccSliceIndex[ccIndex] != sliceCounter) {
      continue;
    }
    const auto& ccInfo = _stats.connectedComponentsInfo[ccIndex];
    ++sliceInfo.ccCount;
    sliceInfo.vertexCount += ccInfo.vertexCount;
    sliceInfo.faceCount += ccInfo.faceCount;
    sliceInfo.indexCount += ccInfo.indexCount;
    vertexDegreeModeHistogram[ccInfo.vertexDegreeMode] += 
      ccInfo.vertexDegreeModeCount;
    if (meshFaceTypeInt > 1) {
      faceDegreeModeHistogram[ccInfo.faceDegreeMode] += 
        ccInfo.faceDegreeModeCount;
      minFaceDegree = std::min(minFaceDegree, ccInfo.minFaceDegree);
      maxFaceDegree = std::max(maxFaceDegree, ccInfo.maxFaceDegree);
    }
  }

  auto maxPtr = std::max_element(
    vertexDegreeModeHistogram, vertexDegreeModeHistogram + 16);
  const auto vertexDegreeMode = 
    std::max(int32_t(maxPtr - vertexDegreeModeHistogram), 2);
  int32_t modalFaceDegree;
  if (meshFaceTypeInt > 1) {
    maxPtr = std::max_element(faceDegreeModeHistogram, faceDegreeModeHistogram + 8);
    modalFaceDegree = int32_t(maxPtr - faceDegreeModeHistogram);
  } else {
    minFaceDegree = maxFaceDegree = modalFaceDegree = meshFaceTypeInt + 3;
  }

  sliceInfo.faceType = 
    minmaxFaceDegreeToFaceType(minFaceDegree, maxFaceDegree);

  if (
    _encCtx.sliceAdaptiveStrategies[sliceCounter].indicesCodingStrategy
    == GeometryIndicesCodingStrategy::POLYGON_FAN) {
    sliceInfo.quadDominated = modalFaceDegree == 4 && vertexDegreeMode == 4;
  }

  return Error::OK;
}

Error
GeometryEncoder::divideMeshpartToSlices(const GeometryEncodingParameters& params)
{
  determineRepeatedCCs();

  Error status = Error::OK;
  status = determineCCindicesCodingStrategies(params);
  if (status != Error::OK)
    return status;

  const auto ccCount = _stats.ccCount();
  const auto repeatedCCsliceCount = _stats.repeatedCCsliceCount();
  const auto& repeatedCCs = _stats.repeatedCCs;
  auto& ccSliceIndex = _encCtx.ccSliceIndex;
  auto& sliceAdaptiveStrategies = _encCtx.sliceAdaptiveStrategies;
  const auto& ccAdaptiveStrategies = _encCtx.ccAdaptiveStrategies;

  sliceAdaptiveStrategies.resize(repeatedCCsliceCount);

  for (int32_t ccIndex = 0; ccIndex < ccCount; ++ccIndex) {
    if (repeatedCCs[ccIndex] == ccIndex) {
      sliceAdaptiveStrategies[ccSliceIndex[ccIndex]] =
        ccAdaptiveStrategies[ccIndex];
    } else if (repeatedCCs[ccIndex] < 0) {
      auto i = std::find(
        sliceAdaptiveStrategies.begin() + repeatedCCsliceCount,
        sliceAdaptiveStrategies.end(), ccAdaptiveStrategies[ccIndex]);
      ccSliceIndex[ccIndex] =
        std::distance(sliceAdaptiveStrategies.begin(), i);
      if (i == sliceAdaptiveStrategies.end())
        sliceAdaptiveStrategies.push_back(ccAdaptiveStrategies[ccIndex]);
    }
  }

  return status;
}

Error 
GeometryEncoder::determineRepeatedCCs()
{
  const auto ccCount = _stats.ccCount();
  auto& repeatedCCindices = _stats.repeatedCCindices;
  auto& repeatedCCs = _stats.repeatedCCs;
  auto& ccSliceIndex = _encCtx.ccSliceIndex;
  repeatedCCindices.clear();
  repeatedCCs.assign(ccCount, -1);
  ccSliceIndex.assign(ccCount, -1);

  if (_ctx.connectivityRegularized()) {
    // When connectivity regularization is on, repeated CCs 
    // can have the same regularized connectivity, but different 
    // original connectivity, so we cannot skip coding repeated CCs.
    // Otherwise, regularized edges of repeated CCs will not be coded,
    // thus the original connectivity of repeated CCs cannot be restored.
    _stats.indicesRelabeledCounterInCC.clear();
    return Error::OK;
  }

  std::map<int32_t, std::list<int32_t>> repeatedCCcandidates;
  for (int32_t ccIndex = 0; ccIndex < ccCount; ++ccIndex) {
    const auto& ccInfo = _stats.connectedComponentsInfo[ccIndex];
    if (ccInfo.vertexCount > 21) {
      // Only consider CCs with vertexCount > 21 for repeated CCs.
      repeatedCCcandidates[ccInfo.vertexCount].push_back(ccIndex);
    }
  }

  const auto ptr0 = _stats.indicesRelabeledCounterInCC.data();
  for (int32_t iter = 0; iter < 5; ++iter) {
    for (auto& [vertexCount, candidates] : repeatedCCcandidates) {
      if (candidates.size() < 2) {
        continue;
      }
      const auto cc0Index = candidates.front();
      candidates.pop_front();
      std::list<int32_t> ccIndices{cc0Index};
      const auto& cc0Info = _stats.connectedComponentsInfo[cc0Index];
      for (auto it = candidates.begin(); it != candidates.end();) {
        const auto& ccInfo = _stats.connectedComponentsInfo[*it];
        if (ccInfo.faceCount == cc0Info.faceCount &&
            ccInfo.indexCount == cc0Info.indexCount &&
            arrayEqual(
              ptr0 + ccInfo.ccIndicesStart,
              ptr0 + cc0Info.ccIndicesStart,
              cc0Info.indexCount)) {
          ccIndices.push_back(*it);
          it = candidates.erase(it);
        } else {
          ++it;
        }
      }

      if (ccIndices.size() > 1) {
        // Found repeated CCs.
        const auto sliceIndex = repeatedCCindices.size();
        repeatedCCindices.emplace_back(ccIndices.size());
        auto& repeatedCCidx = repeatedCCindices.back();
        auto i = 0;
        for (const auto ccIndex : ccIndices) {
          repeatedCCs[ccIndex] = cc0Index;
          repeatedCCidx[i++] = ccIndex;
          ccSliceIndex[ccIndex] = sliceIndex;
        }
      }
    }
  }

  _stats.indicesRelabeledCounterInCC.clear();

  return Error::OK;
}

Error
GeometryEncoder::determineCCindicesCodingStrategies(
  const GeometryEncodingParameters& params)
{
  GeometryEncodingContext::AdaptiveStrategies
    strategiesPolygonFanConnectivityGuided;
  strategiesPolygonFanConnectivityGuided.traversalStrategy =
    TraversalStrategy::CONNECTIVITY_GUIDED;

  GeometryEncodingContext::AdaptiveStrategies
    strategiesPolygonFanGeometryGuided;
  strategiesPolygonFanGeometryGuided.traversalStrategy =
    TraversalStrategy::GEOMETRY_GUIDED;

  GeometryEncodingContext::AdaptiveStrategies strategiesNonQuad;
  GeometryEncodingContext::AdaptiveStrategies strategiesQuad;

  strategiesQuad.traversalStrategy =
    params.traversalStrategy == TraversalStrategy::GEOMETRY_GUIDED
      ? TraversalStrategy::GEOMETRY_GUIDED
      : TraversalStrategy::CONNECTIVITY_GUIDED;

  strategiesNonQuad =
    params.traversalStrategy == TraversalStrategy::CONNECTIVITY_GUIDED
    ? strategiesPolygonFanConnectivityGuided
    : strategiesPolygonFanGeometryGuided;

  const auto ccCount = _stats.ccCount();
  auto& ccAdaptiveStrategies = _encCtx.ccAdaptiveStrategies;
  ccAdaptiveStrategies.resize(ccCount, strategiesQuad);

  for (int32_t ccIndex = 0; ccIndex < ccCount; ++ccIndex) {
    const auto& ccInfo = _stats.connectedComponentsInfo[ccIndex];
    const bool isQuad =
      ccInfo.faceDegreeMode == 4 && ccInfo.vertexDegreeMode == 4;
    if (!isQuad) {
      ccAdaptiveStrategies[ccIndex] = strategiesNonQuad;
    }
  }

  if (_stats.repeatedCCsliceCount()) {
    const auto& repeatedCCs = _stats.repeatedCCs;
    for (int32_t ccIndex = 0; ccIndex < ccCount; ++ccIndex) {
      const auto cc0Index = repeatedCCs[ccIndex];
      if (cc0Index >= 0) {
        ccAdaptiveStrategies[ccIndex] = ccAdaptiveStrategies[cc0Index];
      }
    }
  }

  return Error::OK;
}

Error
GeometryEncoder::computeVertexToFaceMap(
  GeometryContext& geomCtx,
  const GeometryReorderingInfo* geomReordering)
{
  const auto& indices = geomCtx.indices();
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto vertexCount = geomCtx.positions().size();
  auto& vertexToFace = geomCtx.vertexToFaceMap();
  vertexToFace.init(vertexCount);
  for (const auto vertexIndex : indices) {
    assert(vertexIndex >= 0 && vertexIndex < vertexCount);
    vertexToFace.incrementNeighborCount(vertexIndex);
  }
  vertexToFace.updateShift();

  const auto& neighbors = vertexToFace.neighbors();
  const auto faceCount = geomCtx.codedFaceCount();
  for (int32_t f = 0; f < faceCount; ++f) {
    const auto faceIndex =
      geomReordering ? geomReordering->inverseFaceMap()[f] : f;
    const auto faceStartIndex = facesStartIndices[faceIndex];
    const auto faceEndIndex = facesStartIndices[faceIndex + 1];
    for (int32_t i = faceStartIndex; i < faceEndIndex; ++i) {
      const auto vertexIndex = indices[i];
      assert(vertexIndex >= 0 && vertexIndex < vertexCount);
      // make sure each faceIndex is not duplicated
      // this could happen if a face is degenerated
      bool found = false;
      const auto start = vertexToFace.neighborsStartIndex(vertexIndex);
      const auto end = vertexToFace.neighborsEndIndex(vertexIndex);
      for (int32_t n = start; n < end; ++n) {
        if (neighbors[n] == faceIndex) {
          found = true;
          break;
        }
      }
      if (!found) {
        vertexToFace.addNeighbor(vertexIndex, faceIndex);
      }
    }
  }
  return Error::OK;
}

Error
GeometryEncoder::checkDuplicatedPositions(const GeometryMeshpart& geometry)
{
  // Compute uniquePositionMap.
  const auto vertexCount = _ctx.positions().size();
  auto& uniquePositionMap = _encCtx.uniquePositionMap;
  uniquePositionMap.resize(vertexCount);
  std::unordered_map<GVec, int32_t, HashTriangle> uniquePositions(vertexCount);
  int32_t uniquePosCount = 0;
  for (int32_t vindex = 0; vindex < vertexCount; ++vindex) {
    const auto& position = _ctx.position(vindex);
    const auto it = uniquePositions.find(position);
    if (it == uniquePositions.end()) { // new position
      uniquePositions[position] = vindex;
      uniquePositionMap[vindex] = uniquePosCount++;
    } else {
      assert(it->second >= 0 && it->second < vindex);
      assert(uniquePositionMap[it->second] >= 0 && 
             uniquePositionMap[it->second] < uniquePosCount);
      uniquePositionMap[vindex] = uniquePositionMap[it->second];
    }
  }

  auto& info = _ctx.geometryMeshpartInfo();
  // require at least 0.1% of duplicate vertices
  info.deduplicatedValues = vertexCount - uniquePosCount > vertexCount / 1000;
  if (info.deduplicatedValues) {
    _encCtx.duplicatedPositionMap.resize(uniquePosCount);
  }

  return Error::OK;
}

Error
GeometryEncoder::updateGeometryContext(
  const GeometryReorderingInfo& geomReordering,
  GeometryContext& geomCtx)
{
  geomCtx.cornerTable().init(
    geomCtx.indices(), geomCtx.facesStartIndices(),
    &geomReordering.inverseFaceMap(), geomCtx.reconVertexCount());

  // Compute vertexToFaceMap for coding face and crease attributes.
  return computeVertexToFaceMap(geomCtx, &geomReordering);
}

Error
GeometryEncoder::updateGeometryReordering(
  const GeometryContext& geomCtx,
  GeometryReorderingInfo& geomReordering)
{
  if (geomCtx.connectivityRegularized()) {
    const auto status = geomReordering.computeFaceReorderingConnReg(geomCtx);
    if (status != Error::OK)
      return status;
  }

  return computeCornerMap(geomCtx, geomReordering);
}

Error
GeometryEncoder::computeCornerMap(
  const GeometryContext& geomCtx,
  GeometryReorderingInfo& geomReordering)
{
  const auto faceCount = geomCtx.codedFaceCount();
  const auto indexCount = geomCtx.codedIndexCount();
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  const auto& ifmap = geomReordering.inverseFaceMap();
  const auto& facesRotations = geomReordering.faceIndicesRotations();
  auto& cmap = geomReordering.cornerMap();
  for (int32_t f = 0, ccounter = 0; f < faceCount; ++f) {
    const auto findex = ifmap[f];
    assert(findex >= 0 && findex < faceCount);
    const auto rot = facesRotations[findex];
    const auto k0 = facesStartIndices[findex];
    const auto k1 = facesStartIndices[findex + 1];
    const auto faceDegree = k1 - k0;
    for (int32_t k = k0; k < k1; ++k) {
      const auto cindex = k0 + (k - k0 + rot) % faceDegree;
      assert(cindex >= 0 && cindex < indexCount);
      cmap[cindex] = ccounter++;
    }
  }

  return Error::OK;
}

Box3<int32_t>
GeometryEncoder::computeBoundingBox(const GeometryMeshpart& geometry)
{
  const auto vertexCount = geometry.info.vertexCount;
  const auto& positions = geometry.buffers.positions;
  Box3<int32_t> bbox {
    std::numeric_limits<int32_t>::max(),
    std::numeric_limits<int32_t>::lowest()};
  for (int32_t v = 0; v < vertexCount; ++v) {
    const auto pt = positions.vectorAtIndex<int32_t>(v);
    for (int32_t k = 0; k < 3; ++k) {
      bbox.max[k] = std::max(bbox.max[k], pt[k]);
      bbox.min[k] = std::min(bbox.min[k], pt[k]);
    }
  }
  return bbox;
}

GVec
GeometryEncoder::computeRange(const GBox& bbox)
{
  GVec range;
  for (int32_t a = 0; a < 3; ++a) {
    const auto delta = int64_t(bbox.max[a]) - int64_t(bbox.min[a]);
    assert(delta >= 0);
    range[a] = xtd::bit_width(uint64_t(delta));
  }
  return range;
}

}  // namespace pmc
