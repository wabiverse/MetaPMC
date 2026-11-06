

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

#include <lib/private/attribute/pmSparseAttributeIndicesDecoder.hpp>

namespace pmc {

Error SparseAttributeIndicesDecoder::init()
{
  return Error::OK;
}

Error SparseAttributeIndicesDecoder::decode(IndicesArithmeticDecoder& dec) {

  _log << "Sparse indices\n";

  auto& indices = _attrCtx.attributeIndices();
  const auto indexCount = _attrCtx.attributeIndexCount();
  int32_t lastAttributeIndexDelta{0};
  int32_t lastAttributeIndex{0};
  for (int32_t i = 0; i < indexCount; ++i) {
    const auto res = dec.decodeIndexDelta();
    const auto indexDelta = res + lastAttributeIndexDelta;
    const auto attributeIndex = indexDelta + lastAttributeIndex;
    lastAttributeIndex = attributeIndex;
    lastAttributeIndexDelta = indexDelta;
    indices[i] = attributeIndex;

    _log << "\t " << i << " -> " << attributeIndex << " " << res << "\n";
  }

  _log.flush();

  return Error::OK;
}

Error SparseAttributeCreaseIndicesDecoder::decode(IndicesArithmeticDecoder& dec) {

  _log << "Crease\n";

  auto& attributes = _attrCtx.attributes();
  auto& indices = _attrCtx.attributeIndices();
  const auto& origin = _attrCtx.attributeOrigin();
  const auto indexCount = _attrCtx.attributeIndexCount();
  const auto creaseCount = _attrCtx.vectorCount();

  int32_t lastVertex = -1;
  int32_t prevInitVertex = 0;
  int32_t indexCounter = 0;
  std::vector<int32_t> predictions;
  const auto creaseCountMinus1 = creaseCount - 1;
  for (int32_t i = 0, c = 0; c < creaseCount; ++c) {
    auto& firstVertex = indices[i];
    const auto isInitCrease = c == 0 ? true : dec.decodeIsInitCrease();
    if (c < creaseCountMinus1) {
      attributes[c] = dec.decodeIndexDelta(0, false);
      indexCounter += attributes[c] + origin[0];
    } else {
      attributes[c] = indexCount - indexCounter - origin[0];
    }
    _log << "\t " << c << " -> " << isInitCrease << " " << attributes[c] << "\n";

    if (isInitCrease) {
      const auto residual = dec.decodeIndexDelta(1, false);
      firstVertex = prevInitVertex + residual;
      prevInitVertex = firstVertex;
      _predictor->resetCache(firstVertex);
      _log << "\t\t " << i << " -> " << firstVertex << " " << residual << "\n";
    } else {
      firstVertex = lastVertex;
    }

    lastVertex = firstVertex;
    const auto endIndex = i + attributes[c] + origin[0];
    for (++i; i < endIndex; ++i) {
      auto& currVertex = indices[i];
      _predictor->computePredictors(predictions);
      const auto ctxIndex = _predictor->countCached() - 1;
      const auto predIndex = dec.decodePredictorIndex(ctxIndex, false);
      int32_t residual;
      if (predIndex < predictions.size()) {
        residual = 0;
        currVertex = predictions[predIndex];
        _predictor->addToCache(currVertex);
      } else {
        residual = dec.decodeIndexDelta(2);
        currVertex = lastVertex + residual;
        _predictor->resetCache(currVertex);
      }
      lastVertex = currVertex;
      _log << "\t\t " << i << " -> " << currVertex << " " << residual << "\n";
    }
  }

  _log.flush();

  return Error::OK;
}

}  // namespace pmc
