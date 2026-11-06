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

#include <lib/private/pmDecoderImpl.hpp>

#include <lib/private/pmHighLevelSyntax.hpp>

namespace pmc {

Error
Decoder::Impl::inspect(
  const ByteBuffer& bitstream, const InspectionDelegate& delegate)
{
  _shouldDecode.clear();
  return process(bitstream, &delegate, nullptr);
}

Error
Decoder::Impl::decode(
  const ByteBuffer& bitstream, const DecodingDelegate& delegate)
{
  return process(bitstream, nullptr, &delegate);
}

Error
Decoder::Impl::process(
  const ByteBuffer& bitstream,
  const InspectionDelegate* inspectDelegate,
  const DecodingDelegate* decodeDelegate)
{
  // To track whether we are on the first data unit
  uint32_t dataUnitCtr = 0;

  ByteBuffer ibuffer;
  ibuffer.size = 0;
  ibuffer.capacity = bitstream.size;
  ibuffer.data = bitstream.data;
  DataUnitInfo dataUnitInfo;
  while (ibuffer.size < bitstream.size) {
    dataUnitCtr++;

    auto status =
      HighLevelSyntaxReader::parseUnitHeader(ibuffer, dataUnitInfo);
    if (status != Error::OK) {
      return status;
    }
    ibuffer.size += HighLevelSyntaxReader::unitHeaderSize();
    const ByteBuffer dataUnitBuffer {
      dataUnitInfo.sizeInBytes, 0, ibuffer.data + ibuffer.size};

    ibuffer.size += dataUnitInfo.sizeInBytes;
    if (ibuffer.size > ibuffer.capacity)
      return Error::INPUT_BUFFER_OVERFLOW;

    switch (dataUnitInfo.type) {
    case PayloadType::VERSION: {
        // Version data unit must be first in sequence
        assert(dataUnitCtr == 1);
        VersionDataUnit vdu;
        status = HighLevelSyntaxReader::parseVersionHeader(
          dataUnitBuffer, vdu);
        if (status != Error::OK || vdu.std_version != vdu.supportedVersion)
          return Error::VERSION_UNSUPPORTED;
      }
      break;
    case PayloadType::SEQUENCE_PARAMETER_SET:
      status = HighLevelSyntaxReader::parseSequenceParameterSet(
        dataUnitBuffer, _sequenceParameterSet);
      break;

    case PayloadType::GEOMETRY_PARAMETER_SET: {
      GeometryParameterSet gps;
      status = HighLevelSyntaxReader::parseGeometryParameterSet(
        dataUnitBuffer, gps);
      break;
    }

    case PayloadType::ATTRIBUTE_PARAMETER_SET: {
      AttributeParameterSet aps;
      status = HighLevelSyntaxReader::parseAttributeParameterSet(
        dataUnitBuffer, aps);
      break;
    }

    case PayloadType::GEOMETRY_I_MESHPART:
      if (inspectDelegate != nullptr) {
        status =
          inspectGeometryIntraMeshpartHeader(dataUnitBuffer, *inspectDelegate);
      }
      if (status == Error::OK && decodeDelegate != nullptr) {
        status = decodeGeometryIntraMeshpart(dataUnitBuffer, *decodeDelegate);
      }
      break;

    case PayloadType::ATTRIBUTE_I_MESHPART:
      if (inspectDelegate != nullptr) {
        status =
          inspectAttributeIntraMeshpartHeader(dataUnitBuffer, *inspectDelegate);
      }
      if (status == Error::OK && decodeDelegate != nullptr) {
        status = decodeAttributeIntraMeshpart(dataUnitBuffer, *decodeDelegate);
      }
      break;

    default: return Error::DATA_UNIT_UNKNOWN;
    };
    if (status != Error::OK) {
      return status;
    }
  }
  return Error::OK;
}

Error
Decoder::Impl::inspectGeometryIntraMeshpartHeader(
  const ByteBuffer& ibuffer, const InspectionDelegate& delegate)
{
  ImplGeomMeshpartInfo info;
  auto status = GeometryDecoder::parseMeshpartInfo(
    ibuffer, _sequenceParameterSet, GeometryParameterSet{}, info);
  if (status != Error::OK) {
    return status;
  }
  const MeshpartUniqueID uniqueID(-1, info.frameOrderCount, info.meshpartId);
  if (_shouldDecode.find(uniqueID) != _shouldDecode.end()) {
    return Error::GEOMETRY_MESHPART_DUPLICATED_ID;
  }
  return delegate.onInspectGeometryMeshpart(info, _shouldDecode[uniqueID]);
}

Error
Decoder::Impl::decodeGeometryIntraMeshpart(
  const ByteBuffer& ibuffer, const DecodingDelegate& delegate)
{
  ImplGeomMeshpartInfo info;
  auto status = GeometryDecoder::parseMeshpartInfo(
    ibuffer, _sequenceParameterSet, GeometryParameterSet{}, info);
  if (status != Error::OK) {
    return status;
  }
  const MeshpartUniqueID uniqueID(-1, info.frameOrderCount, info.meshpartId);
  const auto it = _shouldDecode.find(uniqueID);
  if (it == _shouldDecode.end()) {
    return Error::GEOMETRY_MESHPART_UNEXPECTED_ID;
  }
  if (!it->second) {
    return Error::OK;
  }
  GeometryMeshpart geometryMeshpart;
  geometryMeshpart.info = info;
  status = delegate.onStartGeometryMeshpartDecoding(
    geometryMeshpart.info, geometryMeshpart.buffers);
  if (status != Error::OK) {
    return status;
  }
  status = _geometryDecoder.decode(
    ibuffer, _sequenceParameterSet, GeometryParameterSet{}, geometryMeshpart);
  if (status != Error::OK) {
    return status;
  }
  return delegate.onEndGeometryMeshpartDecoding(geometryMeshpart, ibuffer.capacity);
}

void Decoder::Impl::updateAttributeInfo(
  AttributeMeshpartInfo &info,
  const GeometryMeshpartInfo *geomInfo)
{
  info.vectorCount = info.outputVectorCount;
  info.indexCount = info.outputIndexCount;
}

Error
Decoder::Impl::inspectAttributeIntraMeshpartHeader(
  const ByteBuffer& ibuffer, const InspectionDelegate& delegate)
{
  AttributeMeshpartInfo info;
  auto status = AttributeDecoder::parseMeshpartInfo(
    ibuffer, _sequenceParameterSet, AttributeParameterSet{}, info);
  if (status != Error::OK) {
    return status;
  }

  updateAttributeInfo(info);

  const MeshpartUniqueID geomUniqueID(-1, info.frameOrderCount, info.meshpartId);
  if (_shouldDecode.find(geomUniqueID) == _shouldDecode.end()) {
    return Error::ATTRIBUTE_MESHPART_ASSOCIATED_GEOMETRY_MESHPART_NOT_DECODED;
  }

  const MeshpartUniqueID uniqueID(
    info.attributeId, info.frameOrderCount, info.meshpartId);
  if (_shouldDecode.find(uniqueID) != _shouldDecode.end()) {
    return Error::ATTRIBUTE_MESHPART_DUPLICATED_ID;
  }

  return delegate.onInspectAttributeMeshpart(info, _shouldDecode[uniqueID]);
}

Error
Decoder::Impl::decodeAttributeIntraMeshpart(
  const ByteBuffer& ibuffer, const DecodingDelegate& delegate)
{
  AttributeMeshpartInfo info;
  auto status = AttributeDecoder::parseMeshpartInfo(
    ibuffer, _sequenceParameterSet, AttributeParameterSet{}, info);
  if (status != Error::OK) {
    return status;
  }
  updateAttributeInfo(info);

  const MeshpartUniqueID uniqueID(
    info.attributeId, info.frameOrderCount, info.meshpartId);
  const auto it = _shouldDecode.find(uniqueID);
  if (it == _shouldDecode.end()) {
    return Error::GEOMETRY_MESHPART_UNEXPECTED_ID;
  }
  if (!it->second) {
    return Error::OK;
  }

  AttributeMeshpart attributeMeshpart;
  const auto& geomInfo =
    _geometryDecoder.geometryContext().originalMeshpartInfo();
  status = delegate.onStartAttributeMeshpartDecoding(
      info, geomInfo, attributeMeshpart.buffers);
  if (status != Error::OK) {
    return status;
  }

  auto* const attrDec = [&]() -> AttributeDecoder* {
    if (info.sparse)
      return &_attributeDecoder.emplace<SparseAttributeDecoder>();

    switch (info.scope) {
      using enum AttributeScope;
      case VERTEX: return &_attributeDecoder.emplace<VertexAttributeDecoder>();
      case CORNER: return &_attributeDecoder.emplace<CornerAttributeDecoder>();
      case FACE:   return &_attributeDecoder.emplace<FaceAttributeDecoder>();
      default: return nullptr;
    }
  }();

  if (!attrDec)
    return Error::ATTRIBUTE_MESHPART_UNEXPECTED_ATTRIBUTE_SCOPE;

  status = attrDec->decode(
      ibuffer, _sequenceParameterSet, AttributeParameterSet{},
      _geometryDecoder.geometryContext(), attributeMeshpart);
  if (status != Error::OK) {
    return status;
  }

  updateAttributeInfo(attributeMeshpart.info, &geomInfo);
  return delegate.onEndAttributeMeshpartDecoding(
    attributeMeshpart, ibuffer.capacity);
}

}  // namespace pmc
