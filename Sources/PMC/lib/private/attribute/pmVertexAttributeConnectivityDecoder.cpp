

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

#include <lib/private/attribute/pmVertexAttributeConnectivityDecoder.hpp>
#include <lib/private/shared/pmCornerConnectivityDecoder.hpp>

namespace pmc {

Error VertexAttributeConnectivityDecoder::init()
{
  return Error::OK;
}

Error VertexAttributeConnectivityVertexBasedDecoder::decode(
    const GeometryContext& geomCtx,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& vertexToAttributeMap,
    std::vector<int32_t>& attributeToVertexMap) {
  _log << "vertex to attribute map\n";

  const auto vertexCount = geomCtx.reconVertexCount();
  const auto attributeCount = _attrCtx.vectorCount();
  int32_t lastAttributeIndexDelta{0};
  int32_t attributeCounter{0};
  for (int32_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {

    int32_t attributeIndex = -1;
    const auto indexIsNew = attributeCounter == 0
      ? true
      : (attributeCounter >= attributeCount ? false : dec.decodeIndexIsNew());
    if (indexIsNew) {
      attributeIndex = attributeCounter++;
    } else {
      const auto indexDelta =
        dec.decodeIndexDelta(lastAttributeIndexDelta, attributeCounter);
      attributeIndex = attributeCounter - indexDelta - 1;
      lastAttributeIndexDelta = indexDelta;
    }

    assert(attributeIndex >= 0 && attributeIndex < attributeCount);
    vertexToAttributeMap[vertexIndex] = attributeIndex;
    if (attributeToVertexMap[attributeIndex] == -1) {
      attributeToVertexMap[attributeIndex] = vertexIndex;
    }

    _log << "\t " << vertexIndex << " -> "
         << vertexToAttributeMap[vertexIndex] << "\n";
  }

  _log << "\t Remaining attribute count "
       << (attributeCount - attributeCounter) << "\n";

  _log.flush();
  return Error::OK;
}

Error VertexAttributeConnectivityCornerBasedDecoder::decode(
  const GeometryContext& geomCtx,
  IndicesArithmeticDecoder& dec,
  std::vector<int32_t>& vertexToAttributeMap,
  std::vector<int32_t>& attributeToVertexMap) {
    CornerConnectivityCornerBasedDecoder ccd(_attrCtx.vectorCount(), _useTraversal);

    std::vector<int32_t> attrIndices(geomCtx.codedIndexCount());
    auto ret = ccd.decodeWithGeomIndices(
      geomCtx, geomCtx.hasDeduplicatedGeometry(), dec, attrIndices);
    if (ret != Error::OK) {
      return ret;
    }

    const auto& indices = geomCtx.indices();
    for (int32_t i = 0; i < attrIndices.size(); ++i) {
      const int32_t attributeIndex = attrIndices[i];
      const int32_t vertexIndex = indices[i];
      if (attributeToVertexMap[attributeIndex] == -1) {
        attributeToVertexMap[attributeIndex] = vertexIndex;
      }
      vertexToAttributeMap[vertexIndex] = attributeIndex;
    }

    return Error::OK;
  }

}  // namespace pmc
