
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

#include <lib/private/attribute/pmCornerAttributeDecoder.hpp>
#include <lib/private/attribute/pmCornerVertexAttributePredictor.hpp>

#include <numeric>

#include <lib/private/pmConnectivityRegularizer.hpp>

namespace pmc {

Error
CornerAttributeDecoder::init(
  const AttributeMeshpart& attributeMeshpart, const GeometryContext& geomCtx)
{
  // allocate predictor
  const auto predictionStrategy =
    PredictionStrategy(_amph.amph_prediction_strategy);

  switch (predictionStrategy) {
    case PredictionStrategy::LINEAR:
      _predictor = std::make_unique<CornerVertexAttributeLinearPredictor>(*_ctx);
      break;

    case PredictionStrategy::TEX_COORD_GEOMETRY_GUIDED:
      [[fallthrough]];
    case PredictionStrategy::GEOMETRY_GUIDED:
      _predictor = std::make_unique<CornerVertexAttributeGeometryGuidedPredictor>(*_ctx);
      break;

    case PredictionStrategy::UNITARY_NORMAL_VECTOR:
      _predictor = std::make_unique<CornerVertexAttributeNormalPredictor>(*_ctx);
      break;

    case PredictionStrategy::UNITARY_OCTAHEDRAL_NORMAL_VECTOR:
      _predictor = std::make_unique<CornerVertexAttributeOctahedralNormalPredictor>(*_ctx);
      break;

    default: return Error::ATTRIBUTE_MESHPART_PREDICTION_STRATEGY_NOT_ALLOWED;
  }

  auto ret = AttributeDecoder::init(attributeMeshpart, geomCtx);
  if (ret != Error::OK) {
    return ret;
  }

  if (!_ctx->hasExplicitIndices() &&
      !_ctx->hasDeduplicatedValues()) {
    _connectivityDecoder.reset(nullptr);
    return Error::OK;
  }

  // initialize connectivity encoder
  const auto indicesCodingStrategy =
  AttributeIndicesCodingStrategy(_amph.amph_indices_coding_strategy);
  switch (indicesCodingStrategy) {
    case AttributeIndicesCodingStrategy::CORNER_BASED:
      _connectivityDecoder =
          std::make_unique<CornerConnectivityCornerBasedDecoder>(_cornerAttrCtx->vectorCount(), false);
      break;

    case AttributeIndicesCodingStrategy::CORNER_BASED_WITH_TRAVERSAL:
      _connectivityDecoder =
          std::make_unique<CornerConnectivityCornerBasedDecoder>(_cornerAttrCtx->vectorCount(), true);
      break;

    default: return Error::ATTRIBUTE_MESHPART_INDICES_CODING_STRATEGY_NOT_ALLOWED;
  }
  _connectivityDecoder->setLog(_log);

  return _connectivityDecoder->init(*_cornerAttrCtx->geomCtx());
}

Error
CornerAttributeDecoder::decodeMeshpart(const GeometryContext& geomCtx)
{
  // decode attribute indices
  auto& aindices = _cornerAttrCtx->attributeIndices();
  if (_cornerAttrCtx->hasExplicitIndices() ||
      _cornerAttrCtx->hasDeduplicatedValues()) {
    auto ret = _connectivityDecoder->decode(
      geomCtx, false, _ad.indicesDecoder(), aindices);
    if (ret != Error::OK) {
      return ret;
    }
  } else {
    const auto indexCount = _cornerAttrCtx->attributeIndexCount();
    assert(indexCount == geomCtx.codedIndexCount());
    for (int32_t i = 0; i < indexCount; ++i) {
      aindices[i] = i;
    }
  }

  if (1) {
    _log << "attribute indices\n";
    const auto faceCount = geomCtx.codedFaceCount();
    const auto& vindices = geomCtx.indices();
    const auto& facesStartIndices = geomCtx.facesStartIndices();
    for (int32_t findex = 0; findex < faceCount; ++findex) {
      const auto i0 = facesStartIndices[findex];
      const auto i1 = facesStartIndices[findex + 1];
      _log << "\t\t f" << findex << "[" << (i1 - i0) << "] ";
      for (int32_t i = i0; i < i1; ++i) {
        const auto vindex = vindices[i];
        const auto aindex = aindices[i];
        _log << vindex << '/' << aindex << ' ';
      }
      _log << '\n';
    }
  }

  auto ret = _cornerAttrCtx->computeCornerTable();
  if (ret != Error::OK) {
    return ret;
  }

  if (1) {
    const auto& cornerTable = _cornerAttrCtx->cornerTable();
    const auto cornerCount = cornerTable.cornerCount();
    _log << "corner table  [" << cornerCount << "]\n";
    for (int32_t c = 0; c < cornerCount; ++c) {
      _log << "\t" << c << " -> v=" << cornerTable.vertex(c)
           << " p=" << cornerTable.previous(c) << " p=" << cornerTable.next(c)
           << " o=" << cornerTable.opposite(c)
           << " i=" << aindices[cornerTable.index(c)] << '\n';
    }
  }

  ret = decodeAttributeValues();
  if (ret != Error::OK) {
    return ret;
  }

  // Undo connectivity regularization consistent with geometry.
  return ConnectivityRegularizer::undoRegularization(geomCtx, *_cornerAttrCtx);
}

}  // namespace pmc
