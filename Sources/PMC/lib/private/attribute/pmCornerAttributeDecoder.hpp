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
#include <lib/private/attribute/pmCornerAttributeContext.hpp>
#include <lib/private/shared/pmCornerConnectivityDecoder.hpp>
#include <lib/public/pmc/pmDecoder.hpp>

#include <queue>

namespace pmc {

class CornerAttributeDecoder : public AttributeDecoder {
public:
  CornerAttributeDecoder() : AttributeDecoder()
  {
    _ctx.reset(_cornerAttrCtx = new CornerAttributeContext);
  }
  CornerAttributeDecoder(const CornerAttributeDecoder&) = delete;
  CornerAttributeDecoder& operator=(const CornerAttributeDecoder&) = delete;
  ~CornerAttributeDecoder() = default;

private:
  Error init(
    const AttributeMeshpart& attributeMeshpart,
    const GeometryContext& geomCtx) override final;

  Error decodeMeshpart(const GeometryContext& geomCtx) override final;

private:
  std::unique_ptr<CornerConnectivityDecoder> _connectivityDecoder;
  CornerAttributeContext* _cornerAttrCtx;
};

}  // namespace pmc
