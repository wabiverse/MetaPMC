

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

#include <lib/private/attribute/pmSparseAttributeIndicesEncoder.hpp>

namespace pmc {
Error SparseAttributeIndicesEncoder::init()
{
  return Error::OK;
}

Error SparseAttributeIndicesEncoder::encode(
  IndicesArithmeticEncoder& enc,
  const GeometryReorderingInfo& geomReordering) {

  _log << "Sparse indices\n";

  const auto& indices = _attrCtx.attributeIndices();
  const auto indexCount = _attrCtx.attributeIndexCount();
  int32_t lastAttributeIndexDelta{0};
  int32_t lastAttributeIndex{0};
  for (int32_t i = 0; i < indexCount; ++i) {
    const auto attributeIndex = indices[i];
    assert(attributeIndex >= 0);
    const auto indexDelta = attributeIndex - lastAttributeIndex;
    const auto res = indexDelta - lastAttributeIndexDelta;
    enc.encodeIndexDelta(res);
    lastAttributeIndex = attributeIndex;
    lastAttributeIndexDelta = indexDelta;
    _log << "\t " << i << " -> " << attributeIndex << " " << res << "\n";
  }

  _log.flush();

  return Error::OK;
}

Error SparseAttributeCreaseIndicesEncoder::encode(
  IndicesArithmeticEncoder& enc,
  const GeometryReorderingInfo& geomReordering) {

  _log << "Crease\n";

  const auto& vmap = geomReordering.vertexMap();
  const auto& ivmap = geomReordering.inverseVertexMap();
  const auto& origin = _attrCtx.attributeOrigin();
  const auto& indices = _attrCtx.attributeIndices();
  const auto& attributes = _attrCtx.attributes();
  const auto creaseCount = _attrCtx.vectorCount();

  int32_t lastVertex = -1;
  int32_t prevInitVertex = 0;
  std::vector<int32_t> predictions;
  const auto creaseCountMinus1 = creaseCount - 1;
  for (int32_t i = 0, c = 0; c < creaseCount; ++c) {
    const auto firstVertex = indices[i];
    const auto isInitCrease = firstVertex != lastVertex;
    if (c > 0) {
      enc.encodeIsInitCrease(isInitCrease);
    }
    if (c < creaseCountMinus1) {
      // No need to code the length of the last crease.
      enc.encodeIndexDelta(attributes[c], 0, false);
    }
    _log << "\t " << c << " -> " << isInitCrease << " " << attributes[c] << "\n";

    if (isInitCrease) {
      const auto residual = firstVertex - prevInitVertex;
      assert(residual >= 0);
      enc.encodeIndexDelta(residual, 1, false);
      prevInitVertex = firstVertex;
      _predictor->resetCache(ivmap[firstVertex]);
      _log << "\t\t " << i << " -> " << firstVertex << " " << residual << "\n";
    }

    lastVertex = firstVertex;
    const auto endIndex = i + attributes[c] + origin[0];
    for (++i; i < endIndex; ++i) {
      const auto currVertex = indices[i];
      _predictor->computePredictors(predictions);
      const int32_t predCount = predictions.size();
      int32_t predIndex = predCount;
      for (int32_t p = 0; p < predCount; ++p) {
        if (vmap[predictions[p]] == currVertex) {
          predIndex = p;
          break;
        }
      }
      const auto ctxIndex = _predictor->countCached() - 1;
      enc.encodePredictorIndex(predIndex, ctxIndex, false);

      // If the next vertex in a crease is not
      // an adjacent vertex of the current vertex,
      // we need to encode the residual.
      int32_t residual;
      if (predIndex < predCount) {
        residual = 0;
        _predictor->addToCache(ivmap[currVertex]);
      } else {
        residual = currVertex - lastVertex;
        enc.encodeIndexDelta(residual, 2);
        _predictor->resetCache(ivmap[currVertex]);
      }
      lastVertex = currVertex;
      _log << "\t\t " << i << " -> " << currVertex << " " << residual << "\n";
    }
  }

  _log.flush();

  return Error::OK;
}

}  // namespace pmc
