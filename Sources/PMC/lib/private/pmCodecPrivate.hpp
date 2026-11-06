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

#include <lib/private/xtd/checkedwrappers.hpp>

#include <lib/private/pmMath.hpp>
#include <lib/public/pmc/pmCodec.hpp>

#include <bitset>
#include <vector>
#include <optional>

// Uncomment or set -DPMC_CODEC_DUMP_STATS=1
// #define PMC_CODEC_DUMP_STATS 1

#define UNUSED(x) (void)(x)

namespace pmc {

struct ImplGeomMeshpartInfo : public GeometryMeshpartInfo {
  /** Number of coded vertices */
  int32_t codedVertexCount{0};

  /** Number of coded faces */
  int32_t codedFaceCount{0};

  /** Number of coded indices */
  int32_t codedIndexCount{0};
};

enum State
{
  STATE_PROCESSED = 0,
  STATE_UNPROCESSED = -1,
  STATE_SELECTED = -2
};

enum TFanConfig
{
  TFAN_CONFIG0 = 0,  // RL
  TFAN_CONFIG1 = 1,  // R0
  TFAN_CONFIG2 = 2,  // RX
  TFAN_CONFIG3 = 3,  // 0L
  TFAN_CONFIG4 = 4,  // 0X
  TFAN_CONFIG5 = 5,  // XL
  TFAN_CONFIG6 = 6,  // X0
  TFAN_CONFIG7 = 7,  // 00
  TFAN_CONFIG8 = 8   // XX
};

enum class PredictionConfig
{
  ZERO_NEIGHBORS = 0,
  ONE_NEIGHBORS = 1,
  TWO_NEIGHBORS = 2,
  THREE_NEIGHBORS = 3,
  SIX_NEIGHBORS = 4,
};

struct VertexNeighborhoodInfo {
  int32_t left {-1};
  int32_t right {-1};
  int32_t rpivot {-1};
  int32_t lpivot {-1};
  template<typename F> int32_t contextIndex(const F& isActive) const
  {
    const int32_t ctxIndex =
      2 * (right != -1) + (left != -1) + ((right == left) && (left != -1));
    return ctxIndex & 3 ? ((2 * isActive(right) + isActive(left) - 1) & 3) + 1
                        : ctxIndex;
  }
};

struct Priority {
  Priority() = default;
  Priority(const int32_t k, const int32_t bucketIdx, const int32_t posInBucket)
  {
    key = k;
    bucketIndex = bucketIdx;
    positionInBucket = posInBucket;
  }

  int32_t quantizedKey() const { return std::min(63u, unsigned(key)); }

  int32_t key {0};
  int32_t bucketIndex {-1};
  int32_t positionInBucket {-1};
};

// Represents plane in 3D space.
struct Plane3 {
  // Plane equation: nx*(x-ax) + ny*(y-ay) + nz*(z-az) = 0.
  Vec3<int16_t> n = {0};
  Vec3<int32_t> a = {0};

  // Plane orientation indicator, i.e., normal components n[i[0]] and n[i[2]]
  // are the smallest and the largest, respectively.
  int32_t i[3] {0, 1, 2};
};

using GVec = Vec3<int32_t>;
using GBox = Box3<int32_t>;
struct GeometryPredictorSet {
  std::array<std::optional<GVec>, 4> preds;
  int32_t count {0};
  int32_t predInfo {0};

  // Whether this predictor set has a large prediction neighborhood and is
  // therefore considered more accurate than other predictor sets.
  bool isAccurate {false};

  // Whether prediction should be snapped to plane and to which plane.
  bool snap {false};
  Plane3 snapPlane;
};

template<typename T> using ASubVecT = Vec<T, MaxAttributeCodedComponentCount>;

using AVec = Vec<int32_t, MaxAttributeComponentCount>;
using ABox = Box<int32_t, MaxAttributeComponentCount>;
using ASubVec = Vec<int32_t, MaxAttributeCodedComponentCount>;
using ACodedBox = Box<int32_t, MaxAttributeCodedComponentCount>;

struct AttributePredictorSet {
  std::array<std::optional<ASubVec>, 4> preds;
  int32_t count {0};
  int32_t predInfo {0}; // number of within parallelogram predictions

  // Whether this predictor set has a large prediction neighborhood and is
  // therefore considered more accurate than other predictor sets.
  bool isAccurate {false};
};

using NVec = Vec3<int32_t>;  // normal vector

template<typename T>
bool arrayEqual(
  const T* const a,
  const T* const b,
  const size_t s)
{
  for (size_t i = 0; i < s; ++i) {
    if (a[i] != b[i]) {
      return false;
    }
  }
  return true;
}

inline int32_t 
faceType2vertexDegreeMode(const MeshFaceType faceType)
{
  return faceType == MeshFaceType::TRIANGULAR ? 6 : 4;
}

// For d > 2, FaceDegreeToDiamondAngle[d] = std::round(32*(d-2) / float(d)),
// which means the average diamond angle of corners of a polygon of degree d. 
// e.g. FaceDegreeToDiamondAngle[4] = 16 means the average diamond angle 
// of corners of a quad is 16, which is equivalent to 90 degrees.
// If d > 8, the average diamond angle is capped at 25 (140.625 degrees).
inline constexpr int32_t FaceDegreeToDiamondAngle[10] = 
  {0, 0, 0, 11, 16, 19, 21, 23, 24, 25};

inline int32_t 
getDiamondAngle(const int32_t faceDegree) 
{
  return FaceDegreeToDiamondAngle[std::min(faceDegree, 9)];
}

inline int32_t
diamondAngle2contextIndex(const int32_t diamondAngle) 
{
  return clamp((diamondAngle - 19) >> 1, 0, 15);
}

void computeGeneralizedParallelogramPrediction(
  const int32_t* const A,
  const int32_t* const B,
  const int32_t* const C,
  const int32_t componentsPerAttribute,
  const GVec& pa,
  const GVec& pb,
  const GVec& pc,
  const GVec& pd,
  int32_t* const predictor);

void computeTexCoordinatesPrediction(
  const int32_t* const A,
  const int32_t* const B,
  const GVec& pa,
  const GVec& pb,
  const GVec& pd,
  int32_t* const predictor1,
  int32_t* const predictor2);

void computeTexCoordinatesPrediction(
  const int32_t* const A,
  const int32_t* const B,
  const int32_t* const C,
  const GVec& pa,
  const GVec& pb,
  const GVec& pd,
  int32_t* const predictor);

int32_t computeApproximateDiamondAngle(
  const int64_t u0,
  const int64_t u1,
  const int64_t u2,
  const int64_t v0,
  const int64_t v1,
  const int64_t v2);

int32_t computeApproximateDiamondAngle(const GVec& u, const GVec& v);

void computeInverseAlignedOctahedronTransform(
  ASubVec& normal, const ASubVec& predictor, const int32_t oneOcs);

void computeInverseAlignedOctahedronTransform(
  ASubVec& normal,
  const ASubVec& predictor,
  const AVec& min,
  const int32_t oneOcs);

void computeAlignedOctahedronTransform(
  ASubVec& normal, ASubVec& predictor, const int32_t oneOcs);

const ASubVec computeAlignedOctahedronTransformWithRef(
  const int32_t* normal,
  const ASubVec& ref,
  const int32_t oneOcs);

ASubVec computeAlignedOctahedronTransform(ASubVec predictor);

Error estimateQuantizedCornerNormals(
  const std::vector<GVec>& points,
  const std::vector<int32_t>& facesStartIndexes,
  const std::vector<int32_t>& vindices,
  const std::vector<int32_t>& nindices,
  const int32_t normalCount,
  const bool isVertexAttributeWithExplicitIndices,
  std::vector<NVec>& pnormals,
  const int32_t oneOcs,
  const bool octahedral);

inline Error
estimateQuantizedVertexNormals(
  const std::vector<GVec>& points,
  const std::vector<int32_t>& facesStartIndexes,
  const std::vector<int32_t>& indices,
  std::vector<NVec>& pnormals,
  const int32_t oneOcs,
  const bool octahedral)
{
  return estimateQuantizedCornerNormals(
    points, facesStartIndexes, indices, indices, 
    int32_t(points.size()), false,
    pnormals, oneOcs, octahedral);
}

Error checkGeometryMeshpartBuffers(
  const GeometryMeshpartBuffers& buffers,
  const size_t vertexCount,
  const size_t faceCount,
  const size_t indexCount);

Error checkGeometryMeshpart(const GeometryMeshpart& geometryMeshpart);

Error checkAttributeMeshpartBuffers(
  const AttributeMeshpartBuffers& buffers,
  const size_t vectorCount,
  const size_t componentsPerVector,
  const size_t indexCount);

Error checkAttributeMeshpart(const AttributeMeshpart& attributeMeshpart);

}  // namespace pmc
