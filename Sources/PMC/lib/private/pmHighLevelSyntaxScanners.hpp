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

#include <lib/private/pmBitSerdes.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/public/pmc/pmCodec.hpp>

#include <algorithm>
#include <cstring>
#include <functional>

namespace pmc {
namespace hls {

  namespace {
    template<class Serdes, typename T>
    using serdes_const_t =
      typename std::conditional<is_serializer_v<Serdes>, const T, T>::type;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(Serdes& io, serdes_const_t<Serdes, DataUnitInfo>& du)
  {
    io.un(8, du.type);
    io.un(32, du.sizeInBytes);
    return Error::OK;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(Serdes& io, serdes_const_t<Serdes, VersionDataUnit>& vdu)
  {
    io.str(vdu.std_version);
    io.str(vdu.encoder_version);
    return Error::OK;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(
    Serdes& io, int numComponents,
    serdes_const_t<Serdes, CoordinateSystem>& cs)
  {
    io.ue(cs.ratio_n_minus1);
    io.ue(cs.ratio_m_minus1);

    if constexpr (is_deserializer_v<Serdes>) {
      cs.origin.resize(numComponents);
      cs.origin_scale_log2.resize(numComponents);
    }

    for (int k = 0; k < numComponents; k++)
      io.se(cs.origin[k]);

    for (int k = 0; k < numComponents; k++)
      io.ue(cs.origin_scale_log2[k]);

    return Error::OK;
  }

  template<class Serdes>
  class StringTableSerdes {
    using string_t = serdes_const_t<Serdes, std::string>;
  public:
    void add(Serdes& io, string_t& str)
    {
      bool str_present = !str.empty();
      io.b(str_present);
      if (str_present)
        addUnconditional(str);
    }

    void addUnconditional(string_t& str)
    {
      _table.push_back(std::ref(str));
    }

    void scan(Serdes& io)
    {
      for (auto& str : _table)
        io.strnz(str.get());
    }

  private:
    /* Table of string references */
    std::vector<std::reference_wrapper<string_t>> _table;
  };

  template<class Serdes>
  [[nodiscard]] Error
  scan(Serdes& io, serdes_const_t<Serdes, SequenceParameterSet>& sps)
  {
    StringTableSerdes<Serdes> str_table;

    auto& profileTierLevel = sps.sps_profile_tier_level;
    io.un(6, profileTierLevel.ptl_profile_idc);
    io.un(2, profileTierLevel.ptl_tier_idc);
    io.un(8, profileTierLevel.ptl_level_idc);

    auto& ptl_constraint_flags = profileTierLevel.ptl_constraint_flags;
    for (size_t i = 0;; i++) {
      bool ptl_constraints_continue = i < ptl_constraint_flags.size();
      io.b(ptl_constraints_continue);
      if (!ptl_constraints_continue)
        break;

      if constexpr (is_deserializer_v<Serdes>)
        ptl_constraint_flags.emplace_back();
      io.b(ptl_constraint_flags[i]);
    }

    io.un(4, sps.sps_seq_parameter_set_id);
    io.b(sps.sps_frame_order_hint_present_flag);

    if (sps.sps_frame_order_hint_present_flag)
      io.ue(sps.sps_frame_order_hint_bits);

    auto& geomDesc = sps.sps_geometry_description;
    if (auto err = scan(io, 3, geomDesc.coordSys); err != Error::OK)
      return err;

    io.b(geomDesc.gd_symmetry_enabled);
    str_table.add(io, geomDesc.gd_custom_gui_json);

    auto attrDescCount = uint32_t(sps.sps_attribute_descriptions.size());
    io.ue(attrDescCount);
    if constexpr (is_deserializer_v<Serdes>) {
      if (attrDescCount > MaxAttributeCount)
        return Error::BITSTREAM_CONSTRAINT;
      sps.sps_attribute_descriptions.resize(attrDescCount);
    }

    for (auto& attrDesc : sps.sps_attribute_descriptions) {
      io.ue(attrDesc.ad_attribute_id);
      io.un(8, attrDesc.ad_type);
      if (attrDesc.ad_type == 13)
        str_table.addUnconditional(attrDesc.ad_type_oid);

      io.un(3, attrDesc.ad_scope);
      if (attrDesc.ad_scope == 4)
        io.ue(attrDesc.derivedScope.ad_scoped_attribute_id);
      io.b(attrDesc.ad_indices_interpretation);

      io.ue(attrDesc.ad_num_components);
      if constexpr (is_deserializer_v<Serdes>)
        if (attrDesc.ad_num_components > MaxAttributeComponentCount)
          return Error::BITSTREAM_CONSTRAINT;

      io.ue(attrDesc.ad_coord_sys_proj);

      bool ad_coordinate_system_present {attrDesc.coordSys};
      io.b(ad_coordinate_system_present);
      if (ad_coordinate_system_present) {
        if constexpr (is_deserializer_v<Serdes>)
          attrDesc.coordSys.emplace();

        auto err = scan(io, attrDesc.ad_num_components, *attrDesc.coordSys);
        if (err != Error::OK)
          return err;
      }

      str_table.add(io, attrDesc.ad_attribute_name);
      str_table.add(io, attrDesc.ad_custom_aui_json);
    }

    str_table.scan(io);

    io.b(sps.sps_extension_present_flag);
    io.byte_align();
    return Error::OK;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(Serdes& io, serdes_const_t<Serdes, GeometryParameterSet>& gps)
  {
    io.un(4, gps.gps_geom_parameter_set_id);
    io.byte_align();
    return Error::OK;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(Serdes& io, serdes_const_t<Serdes, AttributeParameterSet>& aps)
  {
    io.un(4, aps.aps_attr_parameter_set_id);
    io.byte_align();
    return Error::OK;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(
    Serdes& io,
    const SequenceParameterSet& sps,
    const GeometryParameterSet& gps,
    serdes_const_t<Serdes, GeometryIntraMeshpartHeader>& gmph)
  {
    io.ue(gmph.gmph_num_primitive_bits_minus1);
    io.un(gmph.gmph_num_primitive_bits_minus1 + 1, 
      gmph.gmph_num_output_vertices_minus1);
    io.un(gmph.gmph_num_primitive_bits_minus1 + 1, gmph.gmph_num_output_faces);
    io.ue(gmph.gmph_num_output_indices_delta);

    io.un(4, gmph.gmph_seq_parameter_set_id);
    io.un(4, gmph.gmph_geom_parameter_set_id);

    if (gmph.gmph_seq_parameter_set_id != sps.sps_seq_parameter_set_id)
      return Error::STATE_ERROR;
    if (gmph.gmph_geom_parameter_set_id != gps.gps_geom_parameter_set_id)
      return Error::STATE_ERROR;

    io.un(sps.sps_frame_order_hint_bits, gmph.gmph_frame_order_hint);
    io.uek(sps.sps_meshpart_id_exp_golomb_order, gmph.gmph_meshpart_id);

    io.ue(gmph.gmph_origin_bits);
    if (gmph.gmph_origin_bits) {
      for (auto& coord : gmph.gmph_origin)
        io.sn(gmph.gmph_origin_bits, coord);
      io.ue(gmph.gmph_origin_log2_scale);
    }

    for (auto& gmph_value_max : gmph.gmph_value_max)
      io.ue(gmph_value_max);

    io.un(gmph.gmph_num_primitive_bits_minus1 + 1, gmph.gmph_num_vertices_minus1);
    io.un(gmph.gmph_num_primitive_bits_minus1 + 1, gmph.gmph_num_faces);
    io.ue(gmph.gmph_num_indices_delta);
    io.un(2, gmph.gmph_face_type);
    io.un(4, gmph.gmph_prediction_strategy);
    io.un(4, gmph.gmph_singleway_prediction_log2_update_period);
    io.b(gmph.gmph_singleway_prediction_initial_weights_present);
    if (gmph.gmph_singleway_prediction_initial_weights_present) {
      for (auto& singlewayPredictionWeight :
          gmph.gmph_singleway_prediction_initial_weights) {
        io.un(6, singlewayPredictionWeight);
      }
    }
    io.un(4, gmph.gmph_multiway_prediction_log2_update_period);
    io.b(gmph.gmph_multiway_prediction_initial_weights_present);
    if (gmph.gmph_multiway_prediction_initial_weights_present) {
      for (auto& multiwayPredictionWeight :
          gmph.gmph_multiway_prediction_initial_weights) {
        io.un(6, multiwayPredictionWeight);
      }
    }
    io.b(gmph.gmph_group_context_mode);
    io.b(gmph.gmph_flip_sign_mode);

    io.b(gmph.gmph_connectivity_regularized);
    io.b(gmph.gmph_deduplicated_values);
    io.b(gmph.gmph_deduplicated_vertices);

    io.b(gmph.gmph_prediction_snap_to_plane);
    if (!gmph.gmph_prediction_snap_to_plane) {
      io.b(gmph.gmph_prev_high_outlier_residual);
    }
    io.b(gmph.gmph_same_high_outlier_residual);
    io.b(gmph.gmph_delta_code_residual);

    // encode symmetry info
    const auto& gd = sps.sps_geometry_description;
    if (gd.gd_symmetry_enabled) {
      bool gmph_symmetry_present = false;
      io.b(gmph_symmetry_present);
      if (gmph_symmetry_present)
        return Error::BITSTREAM_CONSTRAINT;
    }

    io.uek(0, gmph.gmph_num_slices_minus1);
    io.un(5, gmph.gmph_slice_size_bits);

    if constexpr (is_deserializer_v<Serdes>)
      if (gmph.gmph_num_slices_minus1 > 65535)
        return Error::BITSTREAM_CONSTRAINT;

    io.byte_align();
    return Error::OK;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(
    Serdes& io,
    const GeometryIntraMeshpartHeader& gmph,
    serdes_const_t<Serdes, SliceSizeTable>& tbl)
  {
    if constexpr (is_deserializer_v<Serdes>)
      tbl.slice_size.resize(gmph.gmph_num_slices_minus1 + 1);

    if (gmph.gmph_slice_size_bits) {
      // padding: add bits to align table with end of DU
      // NB: at this point, currently byte-aligned.
      const int paddingBits = -tbl.tableLength(gmph) & 7;
      uint32_t padding_zero_nbits = 0;
      io.un(paddingBits, padding_zero_nbits);

      for (auto& slice_size : tbl.slice_size)
        io.un(gmph.gmph_slice_size_bits, slice_size);
    }

    return Error::OK;
  }

template<class Serdes>
  [[nodiscard]] Error
  scan(
    Serdes& io,
    const SequenceParameterSet& sps,
    const GeometryIntraMeshpartHeader& gmph,
    serdes_const_t<Serdes, GeometryIntraSliceHeader>& gsh)
  {
    auto gsh_face_type = gmph.gmph_face_type;
    auto gsh_connectivity_regularized = gmph.gmph_connectivity_regularized;
    if (gmph.gmph_num_slices_minus1) {
      // There are multiple slices in the meshpart
      io.un(gmph.gmph_num_primitive_bits_minus1 + 1, gsh.gsh_num_vertices_minus1);
      io.un(gmph.gmph_num_primitive_bits_minus1 + 1, gsh.gsh_num_faces);
      io.ue(gsh.gsh_num_indices_delta);

      if (gmph.gmph_face_type > 1) {
        io.un(2, gsh.gsh_face_type);
        gsh_face_type = gsh.gsh_face_type;
      }
      
      io.b(gsh.gsh_prediction_info_present_flag);
      if (gsh.gsh_prediction_info_present_flag) {
        io.un(4, gsh.gsh_prediction_strategy);
        io.un(4, gsh.gsh_singleway_prediction_log2_update_period);
        io.b(gsh.gsh_singleway_prediction_initial_weights_present);
        if (gsh.gsh_singleway_prediction_initial_weights_present) {
          for (auto& singlewayPredictionWeight :
              gsh.gsh_singleway_prediction_initial_weights) {
            io.un(6, singlewayPredictionWeight);
          }
        }
        io.un(4, gsh.gsh_multiway_prediction_log2_update_period);
        io.b(gsh.gsh_multiway_prediction_initial_weights_present);
        if (gsh.gsh_multiway_prediction_initial_weights_present) {
          for (auto& multiwayPredictionWeight :
              gsh.gsh_multiway_prediction_initial_weights) {
            io.un(6, multiwayPredictionWeight);
          }
        }
      }
      
      io.b(gsh.gsh_binarization_info_present_flag);
      if (gsh.gsh_binarization_info_present_flag) {
        io.b(gsh.gsh_group_context_mode);
        io.b(gsh.gsh_flip_sign_mode);
      }

      if (gmph.gmph_connectivity_regularized) {
        io.b(gsh.gsh_connectivity_regularized);
        gsh_connectivity_regularized = gsh.gsh_connectivity_regularized;
      }
    }

    if (!gsh_connectivity_regularized) {
      io.ue(gsh.gsh_num_repeated_connected_components);
      if (gsh.gsh_num_repeated_connected_components) {
        io.un(4, gsh.gsh_prediction_refinement_log2_threshold);
        io.un(4, gsh.gsh_translation_refinement_cost_log2_update_count);
      }
    }

    io.un(2, gsh.gsh_polygonfan_traversal_strategy);
    if (gsh_face_type) {
      io.b(gsh.gsh_quad_dominated);
    }

    io.byte_align();
    return Error::OK;
  }

  template<class Serdes>
  [[nodiscard]] Error
  scan(
    Serdes& io,
    const SequenceParameterSet& sps,
    const AttributeParameterSet& aps,
    serdes_const_t<Serdes, AttributeIntraMeshpartHeader>& amph)
  {
    // todo(df): activate the correct SPS to parse this dataunit
    io.un(4, amph.amph_seq_parameter_set_id);
    if (amph.amph_seq_parameter_set_id != sps.sps_seq_parameter_set_id)
      return Error::STATE_ERROR;

    io.un(4, amph.amph_attr_parameter_set_id);
    if (amph.amph_attr_parameter_set_id != aps.aps_attr_parameter_set_id)
      return Error::STATE_ERROR;

    io.un(sps.sps_frame_order_hint_bits, amph.amph_frame_order_hint);
    io.ue(amph.amph_attribute_id);
    io.uek(sps.sps_meshpart_id_exp_golomb_order, amph.amph_meshpart_id);
    io.ue(amph.amph_origin_bits);

    auto attrDesc = sps_attribute_descriptions(sps, amph.amph_attribute_id);
    if (!attrDesc)
      return Error::ATTRIBUTE_MESHPART_MISSING_ATTRIBUTE_ID_IN_SPS;

    if constexpr (is_deserializer_v<Serdes>) {
      amph.amph_origin.resize(attrDesc->ad_num_components);
      amph.amph_value_max.resize(attrDesc->ad_num_components);
    }

    if (amph.amph_origin_bits) {
      for (auto& coord : amph.amph_origin)
        io.sn(amph.amph_origin_bits, coord);
      io.ue(amph.amph_origin_log2_scale);
    } else if constexpr (is_deserializer_v<Serdes>) {
      std::fill(amph.amph_origin.begin(), amph.amph_origin.end(), 0);
    }

    for (auto& amph_value_max : amph.amph_value_max)
      io.ue(amph_value_max);

    if (attrDesc->ad_num_components) {
      io.ue(amph.amph_num_vectors_bits_minus1);
      io.un(amph.amph_num_vectors_bits_minus1 +1, amph.amph_num_vectors_minus1);
    }

    io.b(amph.amph_reconstruct_explicit_indices);
    if (!amph.amph_reconstruct_explicit_indices) {
      io.b(amph.amph_deduplicated_values);
    }

    bool amphIndicesPresent =
      amph.amph_reconstruct_explicit_indices || amph.amph_deduplicated_values;

    if (amphIndicesPresent) {
      io.ue(amph.amph_num_indices_bits);
      if (amph.amph_num_indices_bits) {
        io.un(amph.amph_num_indices_bits, amph.amph_num_indices_minus1);
        io.un(2, amph.amph_indices_coding_strategy);
      }
    }

    if constexpr (is_deserializer_v<Serdes>) {
      amph.amph_output_num_vectors_minus1 = amph.amph_num_vectors_minus1;
      amph.amph_output_num_indices_minus1 = amph.amph_num_indices_minus1;
    }

    if (!amph.amph_reconstruct_explicit_indices || amph.amph_num_indices_bits) {
      io.b(amph.amph_output_num_present);
    }
    if (amph.amph_output_num_present) {
      if (!amph.amph_reconstruct_explicit_indices) {
        if (attrDesc->ad_num_components)
          io.un(
            amph.amph_num_vectors_bits_minus1 + 1,
            amph.amph_output_num_vectors_minus1);
      } else if (amph.amph_num_indices_bits) {
        io.un(amph.amph_num_indices_bits, amph.amph_output_num_indices_minus1);
      }
    }

    io.b(amph.amph_sparse);
    io.un(2, amph.amph_traversal_strategy);
    io.un(4, amph.amph_prediction_strategy);
    io.un(4, amph.amph_singleway_prediction_log2_update_period);
    io.b(amph.amph_singleway_prediction_initial_weights_present);
    if (amph.amph_singleway_prediction_initial_weights_present) {
      for (auto& singlewayPredictionWeight :
          amph.amph_singleway_prediction_initial_weights) {
        io.un(6, singlewayPredictionWeight);
      }
    }
    io.un(4, amph.amph_multiway_prediction_log2_update_period);
    io.b(amph.amph_multiway_prediction_initial_weights_present);
    if (amph.amph_multiway_prediction_initial_weights_present) {
      for (auto& multiwayPredictionWeight :
          amph.amph_multiway_prediction_initial_weights) {
        io.un(6, multiwayPredictionWeight);
      }
    }

    io.b(amph.amph_prev_high_outlier_residual);
    io.b(amph.amph_same_high_outlier_residual);
    if (amph.amph_same_high_outlier_residual)
      io.b(amph.amph_same_high_outlier_last_comp_eligible);
    io.b(amph.amph_delta_code_residual);

    io.byte_align();
    return Error::OK;
  }

}  // namespace hls
}  // namespace pmc
