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

#include <lib/private/attribute/pmCornerAttributeEncoder.hpp>
#include <lib/private/attribute/pmFaceAttributeEncoder.hpp>
#include <lib/private/attribute/pmSparseAttributeEncoder.hpp>
#include <lib/private/attribute/pmVertexAttributeEncoder.hpp>
#include <lib/private/geometry/pmGeometryEncoder.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/public/pmc/pmEncoder.hpp>

#include <variant>

namespace pmc {

class Encoder::Impl {
public:
  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() = default;

  static size_t estimateMaxEncodedSize(
    const GeometryMeshpart& geometry, const GeometryEncodingParameters& params)
  {
    return GeometryEncoder::estimateMaxEncodedSize(geometry, params);
  }

  static size_t estimateMaxEncodedSize(
    const AttributeMeshpart& attribute, const AttributeEncodingParameters& params)
  {
    return AttributeEncoder::estimateMaxEncodedSize(attribute, params);
  }

  Error setProfile(int profileId);

  Error configure(const GeometryInfo& geometryInfo);

  Error configure(const AttributeInfo& attributeInfo);

  Error encode(
    const GeometryMeshpart& geometryMeshpart,
    ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params);

  Error encode(
    const AttributeMeshpart& attributeMeshpart,
    ByteBuffer& outputBuffer,
    const AttributeEncodingParameters& params);

  Error computeGeometryBuffersAfterDecoding(GeometryMeshpartBuffers& buffers);

  const int32_t* vertexIndicesAfterDecoding() const
  {
    return _geometryEncoder.vertexIndicesAfterDecoding();
  }

  const int32_t* faceIndicesAfterDecoding() const
  {
    return _geometryEncoder.faceIndicesAfterDecoding();
  }

  const int32_t* faceIndicesRotationsAfterDecoding() const
  {
    return _geometryEncoder.faceIndicesRotationsAfterDecoding();
  }

  const int32_t*
  attributeIndicesAfterDecoding(const AttributeMeshpartInfo& info) const;

  Error computeAttributeBuffersAfterDecoding(
    const AttributeMeshpartInfo& info, AttributeMeshpartBuffers& buffers) const;

private:
  static Error check(const GeometryInfo& geometryInfo);

  static Error check(const AttributeInfo& attributeInfo);

  Error check(const AttributeMeshpartInfo& attributeMeshpartInfo) const;

  AttributeDescription& attributeDescription(const int32_t attributeId);

  Error writeParameterSets(ByteBuffer& outputBuffer, bool withVdu) const;

private:
  // Indicates that parameter sets have been written out
  bool _parameterSetsSent {false};

  // The following are the active parameter sets.
  //  - All parameter sets are configured during the configuration phase
  //  - Parameter sets may not be changed after they are sent
  SequenceParameterSet _sequenceParameterSet;

  using AttrEncoderUnionT = std::variant<
      VertexAttributeEncoder,
      CornerAttributeEncoder,
      FaceAttributeEncoder,
      SparseAttributeEncoder
    >;

  GeometryEncoder _geometryEncoder;
  AttrEncoderUnionT _attributeEncoder;
};

}  // namespace pmc
