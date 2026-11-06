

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

#include <lib/private/attribute/pmFaceAttributeConnectivityDecoder.hpp>

namespace pmc {

Error FaceAttributeConnectivityDecoder::init()
{
  return Error::OK;
}

Error FaceAttributeConnectivityDecoder::decode(
    const GeometryContext& geomCtx,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& faceToAttributeMap,
    std::vector<int32_t>& attributeToFaceMap) {
  _log << "face to attribute map\n";

  const auto faceCount = geomCtx.codedFaceCount();
  const auto attributeCount = _attrCtx.vectorCount();
  int32_t lastAttributeIndexDelta{0};
  int32_t attributeCounter{0};
  for (int32_t faceIndex = 0; faceIndex < faceCount; ++faceIndex) {

    int32_t attributeIndex = -1;
    const auto indexIsNew = attributeCounter == 0
      ? true
      : (attributeCounter >= attributeCount ? false : dec.decodeIndexIsNew());
    if (indexIsNew) {
      attributeIndex = attributeCounter++;
    } else {  // old attribute index
      const auto indexDelta =
        dec.decodeIndexDelta(lastAttributeIndexDelta, attributeCounter);
      lastAttributeIndexDelta = indexDelta;
      attributeIndex = attributeCounter - indexDelta - 1;
    }

    assert(attributeIndex >= 0 && attributeIndex < attributeCount);
    faceToAttributeMap[faceIndex] = attributeIndex;
    if (attributeToFaceMap[attributeIndex] == -1) {
      attributeToFaceMap[attributeIndex] = faceIndex;
    }

    _log << "\t " << faceIndex << " -> "
         << faceToAttributeMap[faceIndex] << "\n";
  }

  _log << "\t Remaining attribute count "
       << (attributeCount - attributeCounter) << "\n";

  _log.flush();
  return Error::OK;
}

}  // namespace pmc
