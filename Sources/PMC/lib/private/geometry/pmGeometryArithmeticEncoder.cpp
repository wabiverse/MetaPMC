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

#include <lib/private/geometry/pmGeometryArithmeticEncoder.hpp>

namespace pmc {

Error
GeometryArithmeticEncoder::start(
  const ByteBuffer& outputBuffer,
  const GeometryContext& geomCtx,
  const GeometrySliceInfo& sliceInfo,
  const bool groupCtx,
  const bool flipSign)
{
  if (outputBuffer.data == nullptr) {
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;
  }
  _ctx.init(geomCtx, sliceInfo, groupCtx, flipSign);
  _enc.setBuffer(
    uint32_t(outputBuffer.capacity - outputBuffer.size),
    outputBuffer.data + outputBuffer.size);
  _enc.start();
  return Error::OK;
}

Error
GeometryArithmeticEncoder::stop(ByteBuffer& outputBuffer)
{
  const auto acBitstreamSizeInBytes = _enc.stop();
  const auto ret = _enc.status();
  if (ret != Error::OK) {
    return ret;
  }
  outputBuffer.size += acBitstreamSizeInBytes;
  return Error::OK;
}

}  // namespace pmc
