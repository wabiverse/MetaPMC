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

#include <lib/private/geometry/pmGeometryArithmeticDecoder.hpp>

namespace pmc {

//=============================================================================

Error
GeometryArithmeticDecoder::start(
  const ByteBuffer& inputBuffer,
  const GeometryContext& geomCtx,
  const GeometrySliceInfo& sliceInfo,
  const bool groupCtx,
  const bool flipSign)
{
  if (inputBuffer.data == nullptr)
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;

  if (inputBuffer.size >= inputBuffer.capacity)
    return Error::INPUT_BUFFER_OVERFLOW;

  _ctx.init(geomCtx, sliceInfo, groupCtx, flipSign);
  _dec.setBuffer(
    uint32_t(inputBuffer.capacity - inputBuffer.size),
    inputBuffer.data + inputBuffer.size);
  _dec.start();
  return Error::OK;
}

//-----------------------------------------------------------------------------

size_t
GeometryArithmeticDecoder::stop(const ByteBuffer& inputBuffer)
{
  const uint8_t* start = inputBuffer.data + inputBuffer.size;
  const uint8_t* next = _dec.stop();
  return size_t(next - start);
}

//=============================================================================

}  // namespace pmc
