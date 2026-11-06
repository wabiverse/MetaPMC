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

#include <pmc/pmCodec.hpp>

namespace pmc {
struct ConnectivityRegularizationEncodingParameters {
  ConnectivityRegularizationMode mode
    {ConnectivityRegularizationMode::ADAPTIVE};
  int32_t quadMinCountPercent {90};
  int32_t rectMinCountPercent {95};
  int32_t quadMaxIrregularSeamCountPercent {1};
  int32_t rectangleChoicePercent {50};
  int32_t parallelogramChoiceScale {4};
  int32_t neighborQuadChoiceScale {2};
};

struct GeometryEncodingParameters {
  TraversalStrategy traversalStrategy{TraversalStrategy::GUIDED_ADAPTIVE};
  PredictionStrategy predictionStrategy{PredictionStrategy::LINEAR};
  SortingStrategy sortingStrategy{SortingStrategy::ADAPTIVE};
  int32_t singlewayPredictionLog2UpdatePeriod{10};
  int32_t multiwayPredictionLog2UpdatePeriod{10};
  int32_t singlewayPredictorRunningWeightsLog2UpdatePeriod{6};
  int32_t multiwayPredictorRunningWeightsLog2UpdatePeriod{9};
  bool singlewayPredictorInitialWeightsPresent{false};
  bool multiwayPredictorInitialWeightsPresent{false};
  int32_t singlewayPredictorInitialWeights[2] {16, 32};
  int32_t multiwayPredictorInitialWeights[2] {6, 21};
  int32_t predictionRefinementLog2Threshold{4};
  int32_t translationRefinementLog2Threshold{8};
  int32_t translationRefinementCostLog2UpdateCount{4};
  int32_t groupCtx {2};  // 0: off, 1: on, 2: adaptive
  int32_t flipSign {2};  // 0: off, 1: on, 2: adaptive
  ConnectivityRegularizationEncodingParameters connReg;
  bool deduplicateVertices{true};
  bool deduplicateVerticesSimple {false};
  int32_t predictionSnapToPlane{2};  // 0: off, 1: on, 2: adaptive
  int32_t predictionSnapToPlaneMaxSharpness{252};
  int32_t predictionSnapToPlaneMaxRegularity{78};
  DeduplicationStrategy deduplicationStrategy{DeduplicationStrategy::UNQUANTIZED};
  int32_t prevHighOutlierResidual{2};  // 0: off, 1: on, 2: adaptive
  int32_t sameHighOutlierResidual{2};  // 0: off, 1: on, 2: adaptive
  int32_t deltaCodeResidual{2};  // 0: off, 1: on, 2: adaptive

  //> Disable sending of version data unit to simplify bitstream comparisons
  bool disableVersionDuForTesting {false};
};

struct AttributeEncodingParameters {
  TraversalStrategy traversalStrategy{TraversalStrategy::ADAPTIVE};
  PredictionStrategy predictionStrategy{PredictionStrategy::LINEAR};
  AttributeIndicesCodingStrategy indicesCodingStrategy {
    AttributeIndicesCodingStrategy::SKIP};
  int32_t singlewayPredictionLog2UpdatePeriod{10};
  int32_t multiwayPredictionLog2UpdatePeriod{10};
  int32_t singlewayPredictorRunningWeightsLog2UpdatePeriod{10};
  int32_t multiwayPredictorRunningWeightsLog2UpdatePeriod{10};
  bool singlewayPredictorInitialWeightsPresent{false};
  bool multiwayPredictorInitialWeightsPresent{false};
  int32_t singlewayPredictorInitialWeights[2] {16, 32};
  int32_t multiwayPredictorInitialWeights[2] {1, 23};
  int32_t prevHighOutlierResidual{2};  // 0: off, 1: on, 2: adaptive
  int32_t sameHighOutlierResidual{2};  // 0: off, 1: on, 2: adaptive
  int32_t deltaCodeResidual{2};  // 0: off, 1: on, 2: adaptive
  int32_t deduplicateValuesBitfield{
    (0 << int32_t(AttributeScope::VERTEX)) +
    (1 << int32_t(AttributeScope::CORNER)) +
    (0 << int32_t(AttributeScope::FACE)) +
    (0 << int32_t(AttributeScope::EDGE))
  };
  DeduplicationStrategy deduplicationStrategy{DeduplicationStrategy::UNQUANTIZED};
};

class EncoderImpl;

class Encoder {
 public:
  Encoder();
  Encoder(const Encoder &) = delete;
  Encoder &operator=(const Encoder &) = delete;
  ~Encoder();

  /**
   * Estimate the maximum output buffer size necessary to encode the geometry
   * meshpart.
   *
   * @param geometryMeshpart geometry meshpart to be encoded.
   * @param params Encoding parameters for positions and connectivity data.
   *
   * @return Maximum output buffer size in bytes necessary to encode positions
   * and connectivity data.
   */
  static size_t estimateMaxEncodedSize(
      const GeometryMeshpart &geometryMeshpart,
      const GeometryEncodingParameters &params);

  /**
   * Estimate the maximum output buffer size necessary to encode
   * the attribute meshpart.
   *
   * @param attribute attribute to be encoded.
   * @param params Encoding parameters for attribute data.
   *
   * @return Maximum output buffer size in bytes necessary to encode the
   * attribute.
   */
  static size_t estimateMaxEncodedSize(
      const AttributeMeshpart &attribute,
      const AttributeEncodingParameters &params);

  /**
   * Configure geometry encoding options.
   *
   * @param geometryInfo geometry information.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK) or not.
   */
  Error configure(const GeometryInfo &geometryInfo);

  /**
   * Configure attribute encoding options.
   *
   * @param attributeInfo attribute information.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK) or not.
   */
  Error configure(const AttributeInfo &attributeInfo);

  /**
   * Set the standard profile for encoding.
   *
   * @param profileId numeric profile ID in standard.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK) or not.
   */
  Error setProfile(int profileId);


  /**
   * Encode a geometry meshpart.
   *
   * @param geometry geometry meshpart to be encoded.
   * @param outputBuffer Output buffer used to store the encoded bitstream.
   * @param params Encoding parameters for positions and connectivity data.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK) or not.
   */

  Error encode(
    const GeometryMeshpart& geometryMeshpart,
    ByteBuffer& outputBuffer,
    const GeometryEncodingParameters& params);

  /**
   * Compute reordered geometry buffers matching the decoder side.
   *
   * @param buffers reordered geometry buffers matching the decoder side output.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK) or not.
   */
  Error computeGeometryBuffersAfterDecoding(
      GeometryMeshpartBuffers &buffers) const;

  /**
   * Encode an attribute meshpart.
   *
   * @param attributeMeshpart attribute meshpart to be encoded.
   * @param outputBuffer Output buffer used to store the encoded bitstream.
   * @param params Encoding parameters for attribute data.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK) or not.
   */
  Error encode(const AttributeMeshpart &attributeMeshpart, ByteBuffer &outputBuffer,
               const AttributeEncodingParameters &params);

  /**
   * Compute reordered attribute buffers matching the decoder side.
   *
   * @param info attribute meshpart information.
   *
   * @param buffers reordered veretx attributes buffers matching the decoder
   * side output.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK) or not.
   */
  Error computeAttributeBuffersAfterDecoding(
      const AttributeMeshpartInfo &info, AttributeMeshpartBuffers &buffers) const;

  /**
   * Return Face index rotations to to be applied to input face indices in
   * order to match the decoder side face indices.
   *
   * @return index A (@a faceCount) array specifying for each face the
   * rotation to be applied to its indices in order to match the decoder side
   * face indices. For instance, a rotation of 2 applied to the face (a, b, c,
   * d) transform it into the face (c, d, a, b).
   */
  const int32_t *faceIndicesRotationsAfterDecoding() const;

  /**
   * Return Vertex indices as generated on the decoder side.
   *
   * @return (@a pointCount) array specifying the vertices indices as
   * generated on the decoder side.
   */
  const int32_t *vertexIndicesAfterDecoding() const;

  /**
   * Return Face indices as generated on the decoder side.
   *
   * @return A (@a faceCount) array specifying the faces indices as generated
   * on the decoder side.
   */
  const int32_t *faceIndicesAfterDecoding() const;

  /**
   * Return Attribute indices as generated on the decoder side.
   *
   * @param info attribute meshpart information.
   *
   * @return (@a attributeCount) array specifying the attribute indices
   * as generated on the decoder side.
   */
  const int32_t *attributeIndicesAfterDecoding(
      const AttributeMeshpartInfo &info) const;

 private:
  class Impl;
  ::std::unique_ptr<Impl> _impl;
};

}  // namespace pmc
