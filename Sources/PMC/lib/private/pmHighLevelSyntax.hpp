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

#pragma once

#include <lib/public/pmc/pmCodec.hpp>
#include <lib/public/pmc/pmTypesAndConstants.hpp>

#include <algorithm>
#include <bitset>
#include <optional>

namespace pmc {

enum class PayloadType : uint8_t
{
  SEQUENCE_PARAMETER_SET = 0,
  GEOMETRY_PARAMETER_SET = 1,
  ATTRIBUTE_PARAMETER_SET = 2,
  GEOMETRY_I_MESHPART = 3,
  ATTRIBUTE_I_MESHPART = 4,
  VERSION = 255
};

struct DataUnitInfo {
  PayloadType type;
  size_t sizeInBytes;
};

struct CoordinateSystem {
  int32_t ratio_n_minus1 {0};
  int32_t ratio_m_minus1 {0};

  std::vector<int32_t> origin;
  std::vector<int32_t> origin_scale_log2;
};

struct GeometryDescription {
  /** Description of coded coordinate system */
  CoordinateSystem coordSys {
    .ratio_n_minus1 = 0,
    .ratio_m_minus1 = 0,
    .origin = {0,0,0},
    .origin_scale_log2 = {0,0,0},
  };

  /** Whether symmetry tools can be used */
  bool gd_symmetry_enabled {false};

  /** User-defined, JSON-encoded geometry usability information */
  std::string gd_custom_gui_json;
};

struct AttributeDescription {
  /* Attribute identifier referenced by other data units */
  uint32_t ad_attribute_id {0};

  /** Type */
  // to do: add user-defined attruibute types
  uint8_t ad_type {0};

  /** Externally-defined attribute type using ASN.1 OID, when ad_type is 13.
   * NB: DER encoded ASN.1 OID */
  std::string ad_type_oid;

  /** Scope */
  union {
    int32_t ad_scope {0};
    struct {
      // NB: must be 4 (DERIVED).
      int32_t ad_scope;
      int32_t ad_scoped_attribute_id;
    } derivedScope;
  };

  /** Interpretation of attribute indices.
   *   0: value-indexed
   *   1: scope-indexed */
  bool ad_indices_interpretation {false};

  /** Description of coded coordinate system */
  std::optional<CoordinateSystem> coordSys;

  /** Coordinate system projection */
  int32_t ad_coord_sys_proj {0};

  /** Number of coded components */
  int32_t ad_num_components {0};

  /** A descriptive name for the attribute */
  std::string ad_attribute_name;

  /** User-defined, JSON-encoded attribute usability information */
  std::string ad_custom_aui_json;
};

struct ProfileTierLevel {
  /** Profile indicator */
  int32_t ptl_profile_idc {0};

  /** Tier indicator */
  int32_t ptl_tier_idc {0};

  /** Level indicator */
  int32_t ptl_level_idc {0};

  /** Set of flags that identify limits on codec features */
  std::vector<std::bitset<7>> ptl_constraint_flags {};
};

struct SequenceParameterSet {
  ProfileTierLevel sps_profile_tier_level;

  /** Sequence parameter set identifier referenced by other data units */
  int32_t sps_seq_parameter_set_id {0};

  /** Length in bits of gmph_frame_order_hint and amph_frame_order_hint */
  bool sps_frame_order_hint_present_flag {false};
  int32_t sps_frame_order_hint_bits {0};

  /** Length in bits of *_meshpart_id */
  int32_t sps_meshpart_id_exp_golomb_order {0};

  /** Geometry description */
  GeometryDescription sps_geometry_description;

  /** Description of attribute count and information */
  // NB: sps_attribute_descriptions.size() = num_attributes
  std::vector<AttributeDescription> sps_attribute_descriptions;

  /** Extension flag */
  bool sps_extension_present_flag {false};
};

// todo: member function?
inline const AttributeDescription*
sps_attribute_descriptions(
  const SequenceParameterSet& sps, uint32_t attributeId)
{
  auto found = std::find_if(
    sps.sps_attribute_descriptions.begin(),
    sps.sps_attribute_descriptions.end(),
    [attributeId](const AttributeDescription& ad) {
      return ad.ad_attribute_id == attributeId;
    });

  return found == sps.sps_attribute_descriptions.end() ? nullptr : &*found;
}

struct AccessUnitDelimiter {
  /** Frame type */
  int32_t aud_frame_type {0};
};

struct GeometryParameterSet {
  /** Geometry parameter set identifier referenced by other data units */
  int32_t gps_geom_parameter_set_id {0};
};

struct AttributeParameterSet {
  /** Attribute parameter set identifier referenced by other data units */
  int32_t aps_attr_parameter_set_id {0};
};

struct GeometryIntraMeshpartHeader {
  /** Sequence parameter set identifier */
  int32_t gmph_seq_parameter_set_id {0};

  /** Geometry parameter set identifier */
  int32_t gmph_geom_parameter_set_id {0};

  /** Frame order hint */
  int32_t gmph_frame_order_hint {0};

  /** Counter identifying the associated frame */
  int32_t gmph_meshpart_id {0};

  /** Length in bits of gmph_origin */
  int32_t gmph_origin_bits {0};

  /** Meshpart geometry origin given by
   * gmph_origin[k] * (1 << gmph_origin_log2_scale) */
  int32_t gmph_origin[3] {0, 0, 0};
  int32_t gmph_origin_log2_scale {0};

  /** Number of slices in the meshpart */
  int32_t gmph_num_slices_minus1 {0};

  /** Length in bits of each element in slice size table */
  int32_t gmph_slice_size_bits {24};

  /** Maximum codable value */
  int32_t gmph_value_max[3] {0, 0, 0};

  /** Length in bits of gmph_num_vertices_minus1 and gmph_num_faces */
  int32_t gmph_num_primitive_bits_minus1 {0};

  /** Number of vertices */
  int32_t gmph_num_vertices_minus1 {0};

  /** Number of faces */
  int32_t gmph_num_faces {0};

  /** Number of indices delta
   * gmph_num_indices_delta = num_indices - MIN_FACE_VERTEX x gmph_num_faces */
  int32_t gmph_num_indices_delta {0};

  /** Mesh face type */
  int32_t gmph_face_type {0};

  /** Whether connectivity was regularized */
  int32_t gmph_connectivity_regularized {0};

  /** Geometry prediction strategy */
  int32_t gmph_prediction_strategy {0};

  /** Geometry singleway prediction update period */
  int32_t gmph_singleway_prediction_log2_update_period {0};

  /** Whether geometry singleway prediction initial weights are present */
  bool gmph_singleway_prediction_initial_weights_present {false};

  /** Geometry singleway prediction initial weights */
  int32_t gmph_singleway_prediction_initial_weights[2] {0, 0};

  /** Geometry multiway prediction update period */
  int32_t gmph_multiway_prediction_log2_update_period {0};

  /** Whether geometry multiway prediction initial weights are present */
  bool gmph_multiway_prediction_initial_weights_present {false};

  /** Geometry multiway prediction initial weights */
  int32_t gmph_multiway_prediction_initial_weights[2] {0, 0};

  /** Flag indicating whether group context coding is used or not */
  bool gmph_group_context_mode {false};

  /** Flag indicating whether flig sign bit is encoded or sign bit */
  bool gmph_flip_sign_mode {false};

  /** Whether positions were deduplicated during encoding */
  bool gmph_deduplicated_values {false};

  /** Whether the geometry was deduplicated */
  bool gmph_deduplicated_vertices {false};

  /** Whether snapping of geometry predictions to plane was enabled during encoding */
  bool gmph_prediction_snap_to_plane {false};

  /** Whether high outlier residuals were detected based on previous residual during encoding. */
  bool gmph_prev_high_outlier_residual {false};

  /** Whether high outlier residuals were detected based on the components of the same residual during encoding. */
  bool gmph_same_high_outlier_residual {false};

  /** Whether residuals with consistent historic values were delta-coded during encoding. */
  bool gmph_delta_code_residual {false};

  /** Number of output vertices */
  int32_t gmph_num_output_vertices_minus1 {0};

  /** Number of output faces */
  int32_t gmph_num_output_faces {0};

  /** Number of output indices delta
   * gmph_num_output_indices_delta = num_output_indices - 3 x num_output_faces */
  int32_t gmph_num_output_indices_delta {0};

};

struct SliceSizeTable {
  std::vector<int32_t> slice_size;

  static int32_t tableLength(const GeometryIntraMeshpartHeader& gmph) {
    return gmph.gmph_slice_size_bits * (gmph.gmph_num_slices_minus1 + 1);
  }

  static int32_t tableOffset(const GeometryIntraMeshpartHeader& gmph) {
    return (tableLength(gmph) + 7) >> 3;
  }
};

struct GeometryIntraSliceHeader {
  /** Number of vertices */
  int32_t gsh_num_vertices_minus1 {0};

  /** Number of faces */
  int32_t gsh_num_faces {0};

  /** Number of indices delta
   * gsh_num_indices_delta = num_indices - MIN_FACE_VERTEX x gsh_num_faces */
  int32_t gsh_num_indices_delta {0};

  /** Mesh face type */
  int32_t gsh_face_type {0};

  /** Whether connectivity was regularized */
  int32_t gsh_connectivity_regularized {0};

  /** Whether to signal prediction info in the slice */
  bool gsh_prediction_info_present_flag {false};

  /** Geometry prediction strategy */
  int32_t gsh_prediction_strategy {0};

  /** Geometry singleway prediction update period */
  int32_t gsh_singleway_prediction_log2_update_period {0};

  /** Whether geometry singleway prediction initial weights are present */
  bool gsh_singleway_prediction_initial_weights_present {false};

  /** Geometry singleway prediction initial weights */
  int32_t gsh_singleway_prediction_initial_weights[2] {0, 0};

  /** Geometry multiway prediction update period */
  int32_t gsh_multiway_prediction_log2_update_period {0};

  /** Whether geometry multiway prediction initial weights are present */
  bool gsh_multiway_prediction_initial_weights_present {false};

  /** Geometry multiway prediction initial weights */
  int32_t gsh_multiway_prediction_initial_weights[2] {0, 0};

  /** Whether to signal binarization info in the slice */
  bool gsh_binarization_info_present_flag {false};

  /** Flag indicating whether group context coding is used or not */
  bool gsh_group_context_mode {false};

  /** Flag indicating whether flig sign bit is encoded or sign bit */
  bool gsh_flip_sign_mode {false};

  /** Number of connected_components */
  int32_t gsh_num_repeated_connected_components {0};

  /** Geometry prediction refinement threshold */
  int32_t gsh_prediction_refinement_log2_threshold {0};

  /** Translation refinement cost update count */
  int32_t gsh_translation_refinement_cost_log2_update_count {0};

  /** Geometry traversal strategy used in the polygon-fan method */
  int32_t gsh_polygonfan_traversal_strategy {0};

  /** Whether the slice is quad dominated,
   * i.e. face degree mode = vertex degree mode = 4 */
  bool gsh_quad_dominated {false};
};

struct AttributeIntraMeshpartHeader {
  /** Sequence parameter set identifier */
  int32_t amph_seq_parameter_set_id {0};

  /** Attribute parameter set identifier */
  int32_t amph_attr_parameter_set_id {0};
  
  /* Attribute identifier defined in SPS */
  uint32_t amph_attribute_id {0};
  
  /** Frame order hint */
  int32_t amph_frame_order_hint {0};
  
  /** Counter identifying the associated meshpart */
  int32_t amph_meshpart_id {0};
  
  /** Length in bits of amph_origin */
  int32_t amph_origin_bits {0};
  
  /** Meshpart attribute origin given by
   * amph_origin[k] * (1 << amph_origin_log2_scale) */
  std::vector<int32_t> amph_origin;
  int32_t amph_origin_log2_scale {0};
  
  /** Maximum codable attribute value */
  std::vector<int32_t> amph_value_max;
  
  /** Length in bits of amph_num_vectors_minus1 and amph_output_num_vectors_minus1 */
  int32_t amph_num_vectors_bits_minus1 {0};
  
  /** Number of attribute vectors */
  int32_t amph_num_vectors_minus1 {0};

  /** Whether output counts are present */
  bool amph_output_num_present {false};

  /** Number of output attribute vectors */
  int32_t amph_output_num_vectors_minus1 {0};

  /** Length in bits of amph_num_indices */
  int32_t amph_num_indices_bits {0};
  
  /** Number of attribute indices */
  int32_t amph_num_indices_minus1 {-1};

  /** Number of output attribute indices */
  int32_t amph_output_num_indices_minus1 {-1};

  /** Attribute coding method (sparse vs nonsparse) */
  bool amph_sparse {false};

  /** Attribute indices coding strategy */
  int32_t amph_indices_coding_strategy {int32_t(AttributeIndicesCodingStrategy::SKIP)};
  
  /** Attribute traversal strategy */
  int32_t amph_traversal_strategy {0};
  
  /** Attribute prediction strategy */
  int32_t amph_prediction_strategy {0};
  
  /** Attribute singleway prediction update period */
  int32_t amph_singleway_prediction_log2_update_period {0};

  /** Whether attribute singleway prediction initial weights are present */
  bool amph_singleway_prediction_initial_weights_present {false};

  /** Attribute singleway prediction initial weights */
  int32_t amph_singleway_prediction_initial_weights[2] {0, 0};
  
  /** Attribute multiway prediction update period */
  int32_t amph_multiway_prediction_log2_update_period {0};

  /** Whether attribute multiway prediction initial weights are present */
  bool amph_multiway_prediction_initial_weights_present {false};

  /** Attribute multiway prediction initial weights */
  int32_t amph_multiway_prediction_initial_weights[2] {0, 0};

  /** Whether the attribute has explicit indices, or not */
  bool amph_reconstruct_explicit_indices {false};

  /** Whether high outlier residuals are detected based on previous residual during encoding. */
  bool amph_prev_high_outlier_residual {false};

  /** Whether high outlier residuals are detected based on the compoents of the same residual during encoding. */
  bool amph_same_high_outlier_residual {false};

  /** Whether the last component of a residual is eligible for outlier contextualisation */
  bool amph_same_high_outlier_last_comp_eligible {true};

  /** Whether residuals with consistent historic values are delta-coded during encoding. */
  bool amph_delta_code_residual {false};

  /** Whether attribute values were deduplicated, or not */
  bool amph_deduplicated_values {false};
};

struct VersionDataUnit {
  static std::string_view supportedVersion;

  // Version of the bitsteram.  If non-empty, must be the supportedVersion.
  std::string std_version;

  // Informative version of the encoder, not to be used for decision maing.
  std::string encoder_version;
};

class HighLevelSyntaxWriter {
public:
  static size_t unitHeaderSize() { return size_t(5); }

  // Writes the length field.  Requires that outputBuffer.size is the
  // start of a data unit.
  static void
  writeUnitLengthHeader(size_t payloadLength, ByteBuffer& outputBuffer);

  static Error writeVersionHeader(
    const VersionDataUnit& vdu, ByteBuffer& outputBuffer);

  static Error writeSequenceParameterSet(
    const SequenceParameterSet& sps, ByteBuffer& outputBuffer);

  static Error writeGeometryParameterSet(
    const GeometryParameterSet& gps, ByteBuffer& outputBuffer);

  static Error writeAttributeParameterSet(
    const AttributeParameterSet& aps, ByteBuffer& outputBuffer);

  static Error writeGeometryMeshpartHeader(
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    const GeometryIntraMeshpartHeader& gmph,
    ByteBuffer& outputBuffer);

  static Error writeSliceSizeTable(
    const GeometryIntraMeshpartHeader& gmph,
    const SliceSizeTable& tbl,
    ByteBuffer& outputBuffer);

  static Error writeGeometrySliceHeader(
    const SequenceParameterSet& sps,
    const GeometryIntraMeshpartHeader& gmph,
    const GeometryIntraSliceHeader& gsh,
    ByteBuffer& outputBuffer);

  static Error writeAttributeMeshpartHeader(
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    const AttributeIntraMeshpartHeader& amph,
    ByteBuffer& outputBuffer);
};

class HighLevelSyntaxReader {
public:
  static size_t unitHeaderSize() { return size_t(5); }

  static Error
  parseUnitHeader(const ByteBuffer& inputBuffer, DataUnitInfo& info);

  static Error parseVersionHeader(
    const ByteBuffer& inputBuffer, VersionDataUnit& vdu);

  static Error parseSequenceParameterSet(
    const ByteBuffer& inputBuffer, SequenceParameterSet& sps);

  static Error parseGeometryParameterSet(
    const ByteBuffer& inputBuffer, GeometryParameterSet& gps);

  static Error parseAttributeParameterSet(
    const ByteBuffer& inputBuffer, AttributeParameterSet& aps);

  static Error parseGeometryMeshpartHeader(
    const ByteBuffer& inputBuffer,
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    GeometryIntraMeshpartHeader& gmph,
    size_t& headerByteCount);

  static Error parseSliceSizeTable(
    const ByteBuffer& inputBuffer,
    const GeometryIntraMeshpartHeader& gmph,
    SliceSizeTable& tbl);

  static Error parseGeometrySliceHeader(
    const ByteBuffer& inputBuffer,
    const SequenceParameterSet& sps,
    const GeometryIntraMeshpartHeader& gmph,
    GeometryIntraSliceHeader& gsh,
    size_t& headerByteCount);

  static Error parseAttributeMeshpartHeader(
    const ByteBuffer& inputBuffer,
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    AttributeIntraMeshpartHeader& amph,
    size_t& headerByteCount);
};

}  // namespace pmc
