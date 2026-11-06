/*
 * Copyright (c) 2024, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause Clear
 * License was not distributed with this source code in the LICENSE file, you
 * can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If the
 * Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */

#pragma once

#include <assert.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include <pmc/pmTypesAndConstants.hpp>

namespace pmc {

// NB: mesh limits have been increased to permit single-slice coding of
// large quad meshes.
constexpr auto MaxMeshpartId = 255;
constexpr auto MaxGeometryMeshpartVertexCount = (1 << 27) - 1;
constexpr auto MaxGeometryMeshpartFaceCount = (1 << 25) - 1;
constexpr auto MaxGeometryMeshpartIndexCount = (1 << 27) - 1;
constexpr auto MaxGeometryMeshpartRangeLog2 = 28;
constexpr auto MaxGeometryMeshpartRange = (1 << MaxGeometryMeshpartRangeLog2);
constexpr auto MaxAttributeMeshpartRangeLog2 = 28;
constexpr auto MaxAttributMeshpartRange = (1 << MaxAttributeMeshpartRangeLog2);
constexpr auto MaxFaceDegree = (1 << 16);
constexpr auto MaxAttributeCodedComponentCount = 4;
constexpr auto MaxAttributeComponentCount = 64;
constexpr auto MaxAttributeCount = 256;
constexpr auto MaxAttributeMeshpartVectorCount = (1 << 27) - 1;

enum class MeshpartType : uint8_t {
  INTRA = 0,
};

enum class MeshFaceType : uint8_t {
  TRIANGULAR = 0,
  QUADRILATERAL = 1,
  TRIANGULAR_QUADRILATERAL = 2,
  POLYGONAL = 3,
  UNDEFINED = 255
};

enum class CoordSysProjection : uint8_t {
  IDENTITY = 0,
  OCTAHEDRAL = 1,
};

enum class AttributeScope : uint8_t {
  VERTEX = 0,
  CORNER = 1,
  FACE = 2,
  EDGE = 3,
  DERIVED = 4,
  EXTERNAL = 5,
  UNDEFINED = 255
};

enum class Sparsity : bool {
  NONSPARSE = 0,
  SPARSE = 1,
};

enum class IndicesInterpretation : bool {
  /** Indices index attribute values */
  VALUE_INDEXING = 0,

  /** Indices index primitives */
  SCOPE_INDEXING = 1,
};

enum class AttributeType : uint8_t {
  POSITION = 0,
  TEX_COORD = 1,
  NORMAL = 2,
  TANGENT = 3,
  BITANGENT = 4,
  COLOR = 5,
  JOINT = 6,
  WEIGHT = 7,
  FACE_GROUP = 8,
  FACE_GROUP_ID = 9,
  SHARPNESS = 10,
  CREASE = 11,
  HOLE = 12,
  EXTERNAL_DEFINED = 13,
  USER_DEFINED_START = 128,
  DISPLACEMENT = 128, // todo: remove this entry, used for stats only
  USER_DEFINED_END = 255,
  UNDEFINED = 255
};

enum class AttributeIndicesCodingStrategy : uint8_t
{
  SKIP = 0,

  /* for non-sparse attributes */
  CORNER_BASED = 1,
  VERTEX_BASED = 2,
  CORNER_BASED_WITH_TRAVERSAL = 3,
  ADAPTIVE = 4,

  /* for sparse attributes */
  SPARSE_BASED = 1,
  EDGE_BASED = 2,
};

enum class GeometryIndicesCodingStrategy : uint8_t
{
  POLYGON_FAN = 0,
};

enum class ConnectivityRegularizationMode : uint8_t
{
  DISABLE = 0,
  ENABLE = 1,
  ADAPTIVE = 2
};

enum class PredictionStrategy : uint8_t
{
  LINEAR = 0,
  GEOMETRY_GUIDED = 1,
  UNITARY_NORMAL_VECTOR = 2,
  UNITARY_OCTAHEDRAL_NORMAL_VECTOR = 3,
  TEX_COORD_GEOMETRY_GUIDED = 4
};

enum class TraversalStrategy : uint8_t
{
  CONNECTIVITY_GUIDED = 0,
  GEOMETRY_GUIDED = 1,
  GEOMETRY_DEFINED = 2,
  ADAPTIVE = 3,
  GUIDED_ADAPTIVE = 4,  // for geometry
};

enum class DeduplicationStrategy : uint8_t
{
  DEFAULT = 0,
  MANIFOLD = 1,
  UNQUANTIZED = 2,
  UNQUANTIZED_MANIFOLD = 3,
  SKIP = 4,
  ADAPTIVE = 5
};

enum class SortingStrategy : uint8_t { ADAPTIVE = 0, SKIP = 1, MORTON = 2 };

struct Rational {
  /** Numerator */
  int32_t p;

  /** Denominator */
  int32_t q;

  explicit operator float() const { return float(p)/float(q); }
};

struct GeometryInfo {
  /** Coded coordinate system scale */
  Rational coordSys {1,1};

  /** Coded coordinate system origin
   * (in 2^coordSysOriginScaleLog2 coded coordinates) */
  int32_t coordSysOrigin[3] {0,0,0};
  int32_t coordSysOriginScaleLog2[3] {0,0,0};

  /** User-defined, JSON-encoded geometry usability information */
  ::std::string jsonCustomGui;
};

struct AttributeInfo {
  /** Attribute identifier */
  uint32_t attributeId{0};

  /** Number of components */
  int32_t componentsPerVector{0};

  struct CoordinateSystem {
    /** Coded coordinate system scale */
    Rational scale {1,1};

    /** Coded coordinate system origin
     * (in 2^coordSysOriginScaleLog2 coded coordinates) */
    ::std::vector<int32_t> origin;
    ::std::vector<int32_t> originScaleLog2;
  };
  ::std::optional<CoordinateSystem> coordSys;

  /** Coded coordinate system projection */
  CoordSysProjection coordSysProjection {CoordSysProjection::IDENTITY};

  /** Attribute type */
  AttributeType type{AttributeType::UNDEFINED};

  /** Attribute scope */
  union {
    AttributeScope scope{AttributeScope::UNDEFINED};
    struct {
      /** AttributeScope::DERIVED */
      AttributeScope scope;

      /** Attribute id of the attribute that generates the scope. */
      int32_t scopedAttributeId;
    } derivedScope;
  };

  /** Whether attribute has sparse coverage of the scope */
  bool sparse{false};

  /** Interpretation of attribute indices. */
  IndicesInterpretation indicesInterpretation
    {IndicesInterpretation::VALUE_INDEXING};

  /** A descriptive name for the attribute */
  ::std::string name;

  /** User-defined, JSON-encoded attribute usability information */
  ::std::string jsonCustomAui;
};

struct GeometryMeshpartInfo : public GeometryInfo {
  /** Frame order count */
  int32_t frameOrderCount{0};

  /** Geometry meshpart identifier */
  int32_t meshpartId{0};

  /** Number of slices */
  int32_t sliceCount{0};

  /** Number of vertices */
  int32_t vertexCount{0};

  /** Number of faces */
  int32_t faceCount{0};

  /** Number of indices */
  int32_t indexCount{0};

  /** Mesh face type */
  MeshFaceType faceType = MeshFaceType::POLYGONAL;

  /** Whether connectivity is regularized */
  bool connectivityRegularized {false};

  /** Number of removed/added edges by connectivity regularization */
  int32_t regEdgeCount {0};

  /** Whether positions were deduplicated during encoding */
  bool deduplicatedValues {false};

  /** Whether the geometry vertices are deduplicated. */
  bool deduplicatedVertices {false};

  /** Whether the geometry vertices are deduplicated (simple version) */
  bool deduplicatedVerticesSimple {false};

  /** Whether geometry predictions are snapped to plane. */
  bool predictionSnapToPlane {false};

  /** Whether surface sampling is regular. */
  bool isSurfaceSamplingRegular {false};

  /** Whether high outlier residuals are detected based on the previous residual. */
  bool prevHighOutlierResidual {false};

  /** Whether high outlier residuals are detected based on the components of the same residual. */
  bool sameHighOutlierResidual {false};

  /** Whether residuals with consistent historic values are delta-coded. */
  bool deltaCodeResidual {false};
};

struct GeometrySliceInfo {
  /** Geometry meshpart identifier */
  int32_t meshpartId{0};

  /** Number of vertices */
  int32_t vertexCount{0};

  /** Number of faces */
  int32_t faceCount{0};

  /** Number of indices */
  int32_t indexCount{0};

  /** Number of connected components */
  int32_t ccCount{0};

  /** Mesh face type */
  MeshFaceType faceType = MeshFaceType::POLYGONAL;

   /** Whether connectivity is regularized */
  bool connectivityRegularized {false};

  /** Whether the slice is quad dominated,
   * i.e. face degree mode = vertex degree mode = 4 */
  bool quadDominated {false};

  /** Whether connected_components in the slice are repeated (same connectivity) */
  bool repeatedConnectedComponents {false};
};

struct GeometryMeshpartBuffers {
  /** (3 x vertexCount) array of x, y, and z co-ordinates.
   *  No ownership of the data is implied. */
  ArrayBuffer positions;

  /** (3 x vertexCount) array of unquantized x, y, and z co-ordinates.
   *  This array is optional and it may be empty.
   *  No ownership of the data is implied. */
  ArrayBuffer unquantizedPositions;

  /** (1 x @a faceCount) array specifying per face vertex counts.
   *  No ownership of the data is implied. */
  ArrayBuffer faceDegrees;

  /** (1 x @a indexCount) array of face indices
   *  No ownership of the data is implied. */
  ArrayBuffer indices;
};

struct AttributeMeshpartInfo : public AttributeInfo {
  /** Frame counter to indentify the associated frame */
  int32_t frameOrderCount{0};

  /** Meshpart identifier */
  int32_t meshpartId{0};

  /** Number of attribute vectors */
  int32_t vectorCount{0};

  /** Number of indices */
  int32_t indexCount{0};

  /** Number of output attribute vectors */
  int32_t outputVectorCount {0};

  /** Number of output indices */
  int32_t outputIndexCount {0};

  /** Whether indices are explicit, or should derived based on the attribute scope */
  bool explicitIndices{false};

  /** Whether attribute values were deduplicated during encoding, or not */
  bool deduplicatedValues{false};

  /** Whether high outlier residuals are detected based on the previous residual. */
  bool prevHighOutlierResidual {false};

  /** Whether high outlier residuals are detected based on the components of the same residual. */
  bool sameHighOutlierResidual {false};

  /** Whether residuals with consistent historic values are delta-coded. */
  bool deltaCodeResidual {false};

  /** Whether to use texture coordinate predictors for two component attributes. */
  bool useTexCoordinatesPredictors {false};
};

struct AttributeMeshpartBuffers {
  /** (@a componentsPerAttribute x @a attributeCount) array of
   *  attribute components. No ownership of the data is implied.
   */
  ArrayBuffer values;

  /** (@a componentsPerAttribute x @a attributeCount) array of
   *  unquantized attribute components. This array is optional and
   *  it may be empty. No ownership of the data is implied.
   */
  ArrayBuffer unquantizedValues;

  /** (1 x @a indexCount) array of face indices associated with the attribute
   * values.  No ownership of the data is implied.*/
  ArrayBuffer indices;
};

struct AttributeMeshpart {
  AttributeMeshpartInfo info;
  AttributeMeshpartBuffers buffers;
};

struct GeometryMeshpart {
  GeometryMeshpartInfo info;
  GeometryMeshpartBuffers buffers;
  ::std::vector<AttributeMeshpart*> attMeshparts;
};

inline MeshFaceType
minmaxFaceDegreeToFaceType(
  int32_t minFaceDegree, int32_t maxFaceDegree)
{
  if (minFaceDegree == 3 && maxFaceDegree == 3) {
    return MeshFaceType::TRIANGULAR;
  } else if (minFaceDegree == 4 && maxFaceDegree == 4) {
    return MeshFaceType::QUADRILATERAL;
  } else if (minFaceDegree == 3 && maxFaceDegree == 4) {
    return MeshFaceType::TRIANGULAR_QUADRILATERAL;
  }

  return MeshFaceType::POLYGONAL;
}

}  // namespace pmc
