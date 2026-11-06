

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

#include <lib/private/attribute/pmFaceAttributeConnectivityEncoder.hpp>

namespace pmc {
Error FaceAttributeConnectivityEncoder::init()
{
  return Error::OK;
}

Error FaceAttributeConnectivityEncoder::encode(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    ReorderingInfo& attrReordering,
    IndicesArithmeticEncoder& enc) {

  _log << "face to attribute map\n";

  const auto faceCount = geomCtx.codedFaceCount();
  const auto attributeCount = _attrCtx.vectorCount();
  const auto& faceToAttributeMap = _attrCtx.attributeIndices();
  const auto& ifmap = geomReordering.inverseFaceMap();
  auto& amap = attrReordering.map();
  auto& iamap = attrReordering.inverseMap();
  int32_t lastAttributeIndexDelta{0};
  int32_t attributeCounter{0};
  for (int32_t f = 0; f < faceCount; ++f) {
    const auto faceIndex = ifmap[f];
    assert(faceIndex >= 0 && faceIndex < faceCount);
    const auto attributeIndex = faceToAttributeMap[faceIndex];
    assert(attributeIndex >= 0 && attributeIndex < attributeCount);
    const auto isNewAttributeIndex = amap[attributeIndex] == -1;

    if (isNewAttributeIndex) { // new attribute index
      if (attributeCounter > 0) {
        enc.encodeIndexIsNew(true);
      }
      amap[attributeIndex] = attributeCounter;
      iamap[attributeCounter] = attributeIndex;
      ++attributeCounter;
    } else { // old attribute index
      if (attributeCounter < attributeCount) {
        enc.encodeIndexIsNew(false);
      }
      const auto mappedAttributeIndex = amap[attributeIndex];
      const auto indexDelta = attributeCounter - mappedAttributeIndex - 1;
      enc.encodeIndexDelta(
        indexDelta, lastAttributeIndexDelta, attributeCounter);
      lastAttributeIndexDelta = indexDelta;
    }
    _log << "\t " << f << " -> " << amap[attributeIndex] << "\n";
  }

  _log << "\t Remaining attribute count "
       << (attributeCount - attributeCounter) << "\n";

  if (attributeCounter < attributeCount) {
    for (int32_t aindex = 0; aindex < attributeCount; ++aindex) {
      if (amap[aindex] == -1) {
        amap[aindex] = attributeCounter;
        iamap[attributeCounter] = aindex;
        ++attributeCounter;
      }
    }
    assert(attributeCounter == attributeCount);
  }

  _log.flush();
  return Error::OK;
}

}  // namespace pmc
