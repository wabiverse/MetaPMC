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

#include <lib/private/attribute/pmCornerAttributeDecoder.hpp>
#include <lib/private/attribute/pmFaceAttributeDecoder.hpp>
#include <lib/private/attribute/pmSparseAttributeDecoder.hpp>
#include <lib/private/attribute/pmVertexAttributeDecoder.hpp>
#include <lib/private/geometry/pmGeometryDecoder.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmHighLevelSyntax.hpp>
#include <lib/public/pmc/pmDecoder.hpp>

#include <functional>
#include <unordered_map>
#include <variant>

namespace pmc {

class Decoder::Impl {
public:
  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() = default;

  Error
  inspect(const ByteBuffer& bitstream, const InspectionDelegate& delegate);

  Error decode(const ByteBuffer& bitstream, const DecodingDelegate& delegate);

private:
  GeometryMeshpartInfo
  geometryMeshpartInfo(const GeometryIntraMeshpartHeader& meshpartHeader) const;

  Error inspectGeometryIntraMeshpartHeader(
    const ByteBuffer& inputBuffer, const InspectionDelegate& delegate);

  Error decodeGeometryIntraMeshpart(
    const ByteBuffer& ibuffer, const DecodingDelegate& delegate);

  Error inspectAttributeIntraMeshpartHeader(
    const ByteBuffer& inputBuffer, const InspectionDelegate& delegate);

  Error decodeAttributeIntraMeshpart(
    const ByteBuffer& ibuffer, const DecodingDelegate& delegate);

  Error inspectGeometryRefinementMeshpartHeader(
    const ByteBuffer& ibuffer, const InspectionDelegate& delegate);

  Error decodeGeometryRefinementMeshpart(
    const ByteBuffer& ibuffer, const DecodingDelegate& delegate);

  Error process(
    const ByteBuffer& bitstream,
    const InspectionDelegate* inspectDelegate = nullptr,
    const DecodingDelegate* decodeDelegate = nullptr);

  static void updateAttributeInfo(
    AttributeMeshpartInfo &info,
    const GeometryMeshpartInfo *geomInfo = nullptr);

  struct MeshpartUniqueID {
    int32_t attributeId;
    int32_t frameOrderCount;
    int32_t meshpartId;
    MeshpartUniqueID() = default;
    MeshpartUniqueID(
      const int32_t attrId, const int32_t frmOrdrCnt, const int32_t slicId)
    {
      attributeId = attrId;
      frameOrderCount = frmOrdrCnt;
      meshpartId = slicId;
    }

    bool operator==(const MeshpartUniqueID& other) const
    {
      return (
        attributeId == other.attributeId
        && frameOrderCount == other.frameOrderCount
        && meshpartId == other.meshpartId);
    }
  };

  struct MeshpartUniqueIDHasher {
    std::size_t operator()(const MeshpartUniqueID& id) const
    {
      auto seed = std::hash<int32_t>()(id.attributeId);
      seed ^= std::hash<int32_t>()(id.frameOrderCount) + 0x9e3779b9
        + (seed << 6) + (seed >> 2);
      seed ^= std::hash<int32_t>()(id.meshpartId) + 0x9e3779b9 + (seed << 6)
        + (seed >> 2);
      return seed;
    }
  };

private:
  SequenceParameterSet _sequenceParameterSet;

  std::unordered_map<MeshpartUniqueID, bool, MeshpartUniqueIDHasher> _shouldDecode;

  using AttrDecoderUnionT = std::variant<
      VertexAttributeDecoder,
      CornerAttributeDecoder,
      FaceAttributeDecoder,
      SparseAttributeDecoder
    >;

  GeometryDecoder _geometryDecoder;
  AttrDecoderUnionT _attributeDecoder;
};

}  // namespace pmc
