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

#include <lib/private/attribute/pmAttributeDecoder.hpp>
#include <lib/private/attribute/pmFaceAttributeConnectivityDecoder.hpp>
#include <lib/private/attribute/pmFaceAttributeContext.hpp>
#include <lib/public/pmc/pmDecoder.hpp>

namespace pmc {

class FaceAttributeDecoder : public AttributeDecoder {
public:
  FaceAttributeDecoder() : AttributeDecoder()
  {
    _ctx.reset(_faceAttrCtx = new FaceAttributeContext);
  }
  FaceAttributeDecoder(const FaceAttributeDecoder&) = delete;
  FaceAttributeDecoder& operator=(const FaceAttributeDecoder&) = delete;
  ~FaceAttributeDecoder() = default;

private:
  Error init(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx) override final;

  Error decodeMeshpart(const GeometryContext& geomCtx) override final;

  Error decodeValues();

  std::unique_ptr<FaceAttributeConnectivityDecoder> _connectivityDecoder;
  FaceAttributeContext* _faceAttrCtx{nullptr};
};

}  // namespace pmc
