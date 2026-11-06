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

#include <lib/private/pmEncoderImpl.hpp>

#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/public/pmc/pmVersion.hpp>

namespace pmc {

Error
Encoder::Impl::setProfile(int profileId)
{
  if (profileId < 0 || profileId > 63)
    return Error::PROFILE_UNSUPPORTED;
  _sequenceParameterSet.sps_profile_tier_level.ptl_profile_idc = profileId;
  return Error::OK;
}

Error
Encoder::Impl::configure(const GeometryInfo& geometryInfo)
{
  const auto ret = check(geometryInfo);
  if (ret != Error::OK) {
    return ret;
  }

  auto& geometryDescription = _sequenceParameterSet.sps_geometry_description;
  geometryDescription.coordSys.ratio_m_minus1 = geometryInfo.coordSys.p - 1;
  geometryDescription.coordSys.ratio_n_minus1 = geometryInfo.coordSys.q - 1;

  geometryDescription.coordSys.origin.resize(3);
  geometryDescription.coordSys.origin_scale_log2.resize(3);
  for (int k = 0; k < 3; k++) {
    geometryDescription.coordSys.origin[k] = geometryInfo.coordSysOrigin[k];
    geometryDescription.coordSys.origin_scale_log2[k] =
        geometryInfo.coordSysOriginScaleLog2[k];
  }

  geometryDescription.gd_custom_gui_json = geometryInfo.jsonCustomGui;

  return Error::OK;
}

Error
Encoder::Impl::configure(const AttributeInfo& attributeInfo)
{
  const auto ret = check(attributeInfo);
  if (ret != Error::OK) {
    return ret;
  }

  const auto attrCnt = _sequenceParameterSet.sps_attribute_descriptions.size();
  if (attrCnt >= MaxAttributeCount)
    return Error::ATTRIBUTE_COUNT_TOO_GREAT;

  // update attribute description in SPS
  auto& attrDesc = attributeDescription(attributeInfo.attributeId);
  attrDesc.ad_coord_sys_proj = int32_t(attributeInfo.coordSysProjection);

  // todo: improve dimentionality robustness
  if (attributeInfo.coordSys) {
    const auto& aiCoordSys = *attributeInfo.coordSys;
    auto& adCoordSys = attrDesc.coordSys.emplace();
    adCoordSys.ratio_m_minus1 = aiCoordSys.scale.p - 1;
    adCoordSys.ratio_n_minus1 = aiCoordSys.scale.q - 1;
    adCoordSys.origin = aiCoordSys.origin;
    adCoordSys.origin_scale_log2 = aiCoordSys.originScaleLog2;
  }

  attrDesc.ad_num_components = attributeInfo.componentsPerVector;
  attrDesc.ad_scope = int32_t(attributeInfo.scope);
  if (attributeInfo.scope == AttributeScope::DERIVED)
    attrDesc.derivedScope.ad_scoped_attribute_id =
      attributeInfo.derivedScope.scopedAttributeId;

  attrDesc.ad_indices_interpretation =
    bool(attributeInfo.indicesInterpretation);

  attrDesc.ad_type = uint8_t(attributeInfo.type);
  attrDesc.ad_attribute_name = attributeInfo.name;
  attrDesc.ad_custom_aui_json = attributeInfo.jsonCustomAui;
  return Error::OK;
}

Error
Encoder::Impl::encode(
  const GeometryMeshpart& geometryMeshpart,
  ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params)
{
  if (!_parameterSetsSent) {
    _parameterSetsSent = true;
    const bool withVdu = !params.disableVersionDuForTesting;
    const auto ret = writeParameterSets(outputBuffer, withVdu);
    if (ret != Error::OK) {
      return ret;
    }
  }
  return _geometryEncoder.encode(
    _sequenceParameterSet, GeometryParameterSet{},
    geometryMeshpart, outputBuffer, params);
}

Error
Encoder::Impl::encode(
  const AttributeMeshpart& attributeMeshpart,
  ByteBuffer& outputBuffer,
  const AttributeEncodingParameters& params)
{
  const auto status = check(attributeMeshpart.info);
  if (status != Error::OK) {
    return status;
  }

  auto* const attrEnc = [&]() -> AttributeEncoder* {
    if (attributeMeshpart.info.sparse)
      return &_attributeEncoder.emplace<SparseAttributeEncoder>();

    switch (attributeMeshpart.info.scope) {
      using enum AttributeScope;
      case VERTEX: return &_attributeEncoder.emplace<VertexAttributeEncoder>();
      case CORNER: return &_attributeEncoder.emplace<CornerAttributeEncoder>();
      case FACE:   return &_attributeEncoder.emplace<FaceAttributeEncoder>();
      default: return nullptr;
    }
  }();

  if (!attrEnc)
    return Error::ATTRIBUTE_MESHPART_UNEXPECTED_ATTRIBUTE_SCOPE;

  return attrEnc->encode(
      attributeMeshpart, _sequenceParameterSet, AttributeParameterSet{},
      _geometryEncoder.geometryContext(),
      _geometryEncoder.geometryReorderingInfo(), outputBuffer, params);
}

Error
Encoder::Impl::computeGeometryBuffersAfterDecoding(
  GeometryMeshpartBuffers& buffers)
{
  return _geometryEncoder.computeGeometryBuffersAfterDecoding(buffers);
}

Error
Encoder::Impl::computeAttributeBuffersAfterDecoding(
  const AttributeMeshpartInfo& info, AttributeMeshpartBuffers& buffers) const
{
  const auto status = check(info);
  if (status != Error::OK) {
    return status;
  }

  const auto fn = [&]<typename T>(const T& attrEnc) {
    if constexpr (std::is_base_of_v<AttributeEncoder, T>) {
      return attrEnc.computeAttributeBuffersAfterDecoding(
        _geometryEncoder.geometryReorderingInfo(), buffers);
    }
    return Error::STATE_ERROR;
  };

  return std::visit(fn, _attributeEncoder);
}

const int32_t*
Encoder::Impl::attributeIndicesAfterDecoding(
  const AttributeMeshpartInfo& info) const
{
  const auto status = check(info);
  if (status != Error::OK) {
    return nullptr;
  }

  const auto fn = [&]<typename T>(const T& attrEnc) -> const int32_t* {
    if constexpr (std::is_base_of_v<AttributeEncoder, T>)
      return attrEnc.attributeIndicesAfterDecoding(
        _geometryEncoder.geometryReorderingInfo());
    return nullptr;
  };
  return std::visit(fn, _attributeEncoder);
}

Error
Encoder::Impl::check(const GeometryInfo& geometryInfo)
{
  return Error::OK;
}

Error
Encoder::Impl::check(const AttributeInfo& attributeInfo)
{
  if (attributeInfo.componentsPerVector > MaxAttributeComponentCount)
    return Error::ATTRIBUTE_COMPONENT_COUNT_OUT_OF_RANGE;

  // NB: when indices_interpretation is 1, values might not be present
  int minComponents = !bool(attributeInfo.indicesInterpretation);
  if (attributeInfo.componentsPerVector < minComponents)
    return Error::ATTRIBUTE_COMPONENT_COUNT_OUT_OF_RANGE;

  return Error::OK;
}

AttributeDescription&
Encoder::Impl::attributeDescription(const int32_t attributeId)
{
  auto& attributeDescriptions =
    _sequenceParameterSet.sps_attribute_descriptions;
  auto it = std::find_if(
    attributeDescriptions.begin(), attributeDescriptions.end(),
    [attributeId](const AttributeDescription& ad) {
      return ad.ad_attribute_id == attributeId;
    });
  if (it == attributeDescriptions.end()) {
    attributeDescriptions.emplace_back();
    it = std::prev(attributeDescriptions.end());
    it->ad_attribute_id = attributeId;
  }
  return *it;
}

Error
Encoder::Impl::writeParameterSets(ByteBuffer& outputBuffer, bool withVdu) const
{
  Error ret;
  if (withVdu) {
    VersionDataUnit vdu {
      std::string(VersionDataUnit::supportedVersion),
      std::string(pmc::version)};
    ret = HighLevelSyntaxWriter::writeVersionHeader(vdu, outputBuffer);
    if (ret != Error::OK) {
      return ret;
    }
  }

  ret = HighLevelSyntaxWriter::writeSequenceParameterSet(
    _sequenceParameterSet, outputBuffer);
  if (ret != Error::OK) {
    return ret;
  }
  return Error::OK;
}

Error
Encoder::Impl::check(const AttributeMeshpartInfo& ainfo) const
{
  if (!_parameterSetsSent) {
    return Error::ATTRIBUTE_MESHPART_ASSOCIATED_GEOMETRY_MESHPART_NOT_ENCODED;
  }

  const auto attributeId = ainfo.attributeId;
  const auto& attributeDescriptions =
    _sequenceParameterSet.sps_attribute_descriptions;
  auto it = std::find_if(
    attributeDescriptions.begin(), attributeDescriptions.end(),
    [attributeId](const AttributeDescription& ad) {
      return ad.ad_attribute_id == attributeId;
    });
  if (it == attributeDescriptions.end()) {
    return Error::ATTRIBUTE_MESHPART_MISSING_ATTRIBUTE_ID_IN_SPS;
  }

  const auto meshpartId = ainfo.meshpartId;
  if (meshpartId != _geometryEncoder.geometryMeshpartInfo().meshpartId) {
    return Error::ATTRIBUTE_MESHPART_MESHPART_ID_MISMATCH;
  }

  if (it->ad_type != uint8_t(ainfo.type)) {
    return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_TYPE_MISMATCH;
  }

  if (it->ad_scope != int32_t(ainfo.scope)) {
    return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_SCOPE_MISMATCH;
  }

  if (it->ad_indices_interpretation != bool(ainfo.indicesInterpretation)) {
    return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_INTERPRETATION_MISMATCH;
  }

  bool scopeRequiresSparse =
    it->ad_scope == int(AttributeScope::DERIVED)
    || it->ad_scope == int(AttributeScope::EXTERNAL);
  if (it->ad_indices_interpretation || scopeRequiresSparse)
    if (!ainfo.sparse)
      return Error::ATTRIBUTE_MESHPART_ATTRIBUTE_SPARSITY_MISMATCH;

  return Error::OK;
}

}  // namespace pmc
