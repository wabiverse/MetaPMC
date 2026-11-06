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

#include <lib/private/geometry/pmGeometryDecoder.hpp>
#include <lib/private/geometry/pmGeometrySlicePolygonFanDecoder.hpp>
#include <lib/private/shared/pmCornerConnectivityDecoder.hpp>
#include <lib/private/pmConnectivityRegularizer.hpp>
#include <lib/private/pmMath.hpp>

namespace pmc {

Error
GeometryDecoder::parseMeshpartInfo(
  const ByteBuffer& ibuffer,
  const SequenceParameterSet& sps,
  const GeometryParameterSet& gps,
  GeometryIntraMeshpartHeader& gmph,
  ImplGeomMeshpartInfo& meshpartInfo,
  size_t& headerByteCount)
{
  headerByteCount = 0;
  auto status = HighLevelSyntaxReader::parseGeometryMeshpartHeader(
    ibuffer, sps, gps, gmph, headerByteCount);
  if (status != Error::OK) {
    return status;
  }
  if (!gmph.gmph_origin_bits) {
    for (int32_t k = 0; k < 3; ++k) {
      gmph.gmph_origin[k] = 0;
    }
  }
  meshpartInfo.sliceCount = gmph.gmph_num_slices_minus1 + 1;
  meshpartInfo.frameOrderCount = gmph.gmph_frame_order_hint;
  meshpartInfo.meshpartId = gmph.gmph_meshpart_id;

  const auto predNumOutIdx = 3 * gmph.gmph_num_output_faces;
  meshpartInfo.vertexCount = gmph.gmph_num_output_vertices_minus1 + 1;
  meshpartInfo.faceCount = gmph.gmph_num_output_faces;
  meshpartInfo.indexCount = gmph.gmph_num_output_indices_delta + predNumOutIdx;

  if (!inRange(meshpartInfo.vertexCount, 0, MaxGeometryMeshpartVertexCount))
    return Error::BITSTREAM_CONSTRAINT;
  if (!inRange(meshpartInfo.faceCount, 0, MaxGeometryMeshpartFaceCount))
    return Error::BITSTREAM_CONSTRAINT;
  if (!inRange(meshpartInfo.indexCount, 0, MaxGeometryMeshpartIndexCount))
    return Error::BITSTREAM_CONSTRAINT;

  using MFT = MeshFaceType;
  meshpartInfo.faceType = MeshFaceType(gmph.gmph_face_type);
  const auto minFaceDegree = 3 + (meshpartInfo.faceType == MFT::QUADRILATERAL);

  const auto predNumIdx = minFaceDegree * gmph.gmph_num_faces;
  meshpartInfo.codedVertexCount = gmph.gmph_num_vertices_minus1 + 1;
  meshpartInfo.codedFaceCount = gmph.gmph_num_faces;
  meshpartInfo.codedIndexCount = gmph.gmph_num_indices_delta + predNumIdx;

  if (!inRange(meshpartInfo.codedVertexCount, 0, meshpartInfo.vertexCount))
    return Error::BITSTREAM_CONSTRAINT;
  if (!inRange(meshpartInfo.codedFaceCount, 0, meshpartInfo.faceCount))
    return Error::BITSTREAM_CONSTRAINT;
  if (!inRange(meshpartInfo.codedIndexCount, 0, meshpartInfo.indexCount))
    return Error::BITSTREAM_CONSTRAINT;

  const auto& geomDesc = sps.sps_geometry_description;
  meshpartInfo.coordSys.p = geomDesc.coordSys.ratio_m_minus1 + 1;
  meshpartInfo.coordSys.q = geomDesc.coordSys.ratio_n_minus1 + 1;
  for (int k = 0; k < 3; k++) {
    meshpartInfo.coordSysOrigin[k] = geomDesc.coordSys.origin[k];
    meshpartInfo.coordSysOriginScaleLog2[k] =
        geomDesc.coordSys.origin_scale_log2[k];
  }

  meshpartInfo.jsonCustomGui = geomDesc.gd_custom_gui_json;

  meshpartInfo.deduplicatedVertices = gmph.gmph_deduplicated_vertices;
  meshpartInfo.connectivityRegularized = gmph.gmph_connectivity_regularized;
  meshpartInfo.deduplicatedValues = gmph.gmph_deduplicated_values;
  meshpartInfo.predictionSnapToPlane = gmph.gmph_prediction_snap_to_plane;
  meshpartInfo.prevHighOutlierResidual = gmph.gmph_prev_high_outlier_residual;
  meshpartInfo.sameHighOutlierResidual = gmph.gmph_same_high_outlier_residual;
  meshpartInfo.deltaCodeResidual = gmph.gmph_delta_code_residual;

  return Error::OK;
}

Error
GeometryDecoder::decode(
  const ByteBuffer& ibuffer,
  const SequenceParameterSet& sps,
  const GeometryParameterSet& gps,
  GeometryMeshpart& geometryMeshpart)
{
  ImplGeomMeshpartInfo gmpi;
  size_t headerByteCount = 0;
  _status = parseMeshpartInfo(
    ibuffer, sps, gps, _gmph, gmpi, headerByteCount);
  if (_status != Error::OK) {
    return _status;
  }

  geometryMeshpart.info = gmpi;
  _status = checkGeometryMeshpart(geometryMeshpart);
  if (_status != Error::OK) {
    return _status;
  }

  _status = init(gmpi);
  if (_status != Error::OK) {
    return _status;
  }

  ByteBuffer payloadBuffer {
    ibuffer.capacity - headerByteCount, 0, ibuffer.data + headerByteCount};

  _status = decodeMeshpart(payloadBuffer, sps);
  if (_status != Error::OK) {
    return _status;
  }

  if (_ctx.hasDeduplicatedGeometry()) {
    _ctx.cornerTableDedup().init(
      _ctx.indices(), _ctx.facesStartIndices(), nullptr, _ctx.codedVertexCount());

    _status = undoGeometryDeduplication(payloadBuffer);
    if (_status != Error::OK) {
      return _status;
    }
  }

  if (_gmph.gmph_connectivity_regularized) {
    // Restore the original indices by inserting back the removed edges.
    _status = ConnectivityRegularizer::undoRegularization(_ctx);
    if (_status != Error::OK) {
      return _status;
    }

    // Fill meshpart buffers. Use the original indices here.
    _status = fillMeshpartBuffers(geometryMeshpart);
    if (_status != Error::OK) {
      return _status;
    }

    // Copy unregularized indices to `originalIndices`, and
    // move regularized indices to back to `indices`,
    // which is used to decode remaining attributes.
    std::swap(_ctx.indices(), _ctx.originalIndices());
    std::swap(_ctx.facesStartIndices(), _ctx.originalFacesStartIndices());
    std::swap(static_cast<GeometryMeshpartInfo&>(_ctx.geometryMeshpartInfo()), _ctx.originalMeshpartInfo());
  } else {
    // Fill meshpart buffers.
    _status = fillMeshpartBuffers(geometryMeshpart);
    if (_status != Error::OK) {
      return _status;
    }
  }

  _status = updateGeometryContext(_ctx);

  return _status;
}

Error
GeometryDecoder::init(const ImplGeomMeshpartInfo& meshpartInfo)
{
  Vec3<int32_t> gmpMaxVal;
  Vec3<int32_t> gmpOrigin;
  for (int32_t k = 0; k < 3; ++k) {
    gmpMaxVal[k] = _gmph.gmph_value_max[k];
    gmpOrigin[k] = _gmph.gmph_origin[k];
  }

  auto status = _ctx.init(meshpartInfo, gmpOrigin, gmpMaxVal);
  if (status != Error::OK) {
    return status;
  }

  return _decCtx.init();
}

Error
GeometryDecoder::decodeMeshpart(
  ByteBuffer& ibuffer,
  const SequenceParameterSet& sps)
{
  // SliceSize table can be extracted from the end of the DU
  SliceSizeTable sliceSizes;
  ByteBuffer tblBuf = ibuffer;
  tblBuf.size = ibuffer.capacity - sliceSizes.tableOffset(_gmph);
  if (tblBuf.size > ibuffer.capacity)
    return Error::BITSTREAM_CONSTRAINT;

  HighLevelSyntaxReader::parseSliceSizeTable(tblBuf, _gmph, sliceSizes);

  const int32_t sliceCount = _ctx.geometryMeshpartInfo().sliceCount;
  for (int32_t sliceIndex = 0; sliceIndex < sliceCount; ++sliceIndex) {
    int32_t sliceStartPos = ibuffer.size;
    GeometryIntraSliceHeader gsh;
    size_t headerSize;
    auto err = GeometrySliceBaseDecoder::parseSliceHeader(
      ibuffer, _ctx, sps, _gmph, gsh, _decCtx, headerSize);
    if (err != Error::OK)
      return err;

    ibuffer.size += headerSize;

    GeometrySlicePolygonFanDecoder sliceDecoder(_gmph, gsh, _ctx, _decCtx);
    err = sliceDecoder.decode(ibuffer);
    if (err != Error::OK)
      return err;

    int32_t sliceSize = ibuffer.size - sliceStartPos;
    if (_gmph.gmph_slice_size_bits)
      assert(sliceSizes.slice_size[sliceIndex] == sliceSize);
    ++_decCtx.sliceCounter;
  }

  return Error::OK;
}

Error
GeometryDecoder::undoGeometryDeduplication(ByteBuffer inputBuffer)
{
  CornerConnectivityCornerBasedDecoder indicesDecoder(
    _ctx.reconVertexCount(), false);
  ArithmeticDecoder ad;
  ad.setBuffer(
    uint32_t(inputBuffer.capacity - inputBuffer.size),
    inputBuffer.data + inputBuffer.size);
  ad.start();
  // NB: this is performed on the regularized connectivity (if enabled)
  std::vector<int32_t> originalIndices(_ctx.codedIndexCount());
  std::vector<GVec> originalPositions(_ctx.reconVertexCount());
  IndicesArithmeticDecoder dec(ad);
  dec.ctx().init();
  indicesDecoder.decode(_ctx, true, dec, originalIndices);
  for (int32_t i = 0; i < _ctx.codedIndexCount(); ++i) {
    const int32_t srcI = _ctx.indices()[i];
    const int32_t dstI = originalIndices[i];
    originalPositions[dstI] = _ctx.position(srcI);
  }

  // Process any isolated vertices if needed.
  assert(
    originalPositions.size() - indicesDecoder.decodedIndicesCount()
    == _decCtx.isolatedVertices.size());
  for (int32_t ivi = 0; ivi < _decCtx.isolatedVertices.size(); ++ivi) {
    originalPositions[indicesDecoder.decodedIndicesCount() + ivi] =
      _ctx.position(_decCtx.isolatedVertices[ivi]);
  }

  _ctx.deduplicatedIndices() = std::move(_ctx.indices());
  _ctx.positions() = std::move(originalPositions);
  _ctx.indices() = std::move(originalIndices);
  return Error::OK;
}

Error
GeometryDecoder::fillMeshpartBuffers(GeometryMeshpart& geometryMeshpart)
{
  // fixme: avoid updating meshpart information during decoding
  if (_ctx.connectivityRegularized()) {
    const auto& geomInfo = _ctx.geometryMeshpartInfo();
    geometryMeshpart.info.faceType = geomInfo.faceType;
  }

  return _ctx.fillMeshpartBuffers(geometryMeshpart.buffers);
}

Error
GeometryDecoder::updateGeometryContext(
  GeometryContext& geomCtx) {
  geomCtx.cornerTable().init(
    geomCtx.indices(), geomCtx.facesStartIndices(), nullptr,
    geomCtx.reconVertexCount());

  return computeVertexToFaceMap(geomCtx);
}

Error
GeometryDecoder::computeVertexToFaceMap(GeometryContext& geomCtx)
{
  const auto vertexCount = geomCtx.reconVertexCount();
  const auto faceCount = geomCtx.codedFaceCount();
  const auto& indices = geomCtx.indices();
  const auto& facesStartIndices = geomCtx.facesStartIndices();
  auto& vertexToFaceMap = geomCtx.vertexToFaceMap();
  vertexToFaceMap.init(vertexCount);
  for (const auto index : indices) {
    vertexToFaceMap.incrementNeighborCount(index);
  }

  vertexToFaceMap.updateShift();

  for (int32_t findex = 0, ccounter = 0; findex < faceCount; ++findex) {
    const auto k0 = facesStartIndices[findex];
    const auto k1 = facesStartIndices[findex + 1];
    const auto faceDegree = k1 - k0;
    for (int32_t k = k0; k < k1; ++k) {
      const auto vindex = indices[k];
      vertexToFaceMap.addNeighbor(vindex, findex);
    }
  }

  return Error::OK;
}

}  // namespace pmc
