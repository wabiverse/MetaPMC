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

#include <lib/private/attribute/pmFaceAttributeContext.hpp>
#include <lib/private/shared/pmIndicesArithmeticDecoder.hpp>
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class FaceAttributeConnectivityDecoder {
public:
  explicit FaceAttributeConnectivityDecoder(
    const FaceAttributeContext& attributeCtx)
    : _attrCtx(attributeCtx)
  {}
  ~FaceAttributeConnectivityDecoder() = default;

  Error init();

  Error decode(
    const GeometryContext& geomCtx,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& faceToAttributeMap,
    std::vector<int32_t>& attributeToFaceMap);

  void setLog(LogStream& log) { _log.rdbuf(log.rdbuf()); }

protected:
  const FaceAttributeContext& _attrCtx;

  LogStream _log {nullptr};
};

}  // namespace pmc
