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

#include <lib/private/attribute/pmAttributeArithmeticDecoder.hpp>

namespace pmc {

Error
AttributeArithmeticDecoder::start(
  const int32_t dim,
  const ByteBuffer& inputBuffer,
  const bool hasOutlierResidualComponent,
  const int32_t restrictedOutlierResidualComponent)
{
  if (inputBuffer.data == nullptr) {
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;
  }
  _dim = dim;
  _subDim = 0;
  _dec.setBuffer(
    uint32_t(inputBuffer.capacity - inputBuffer.size),
    inputBuffer.data + inputBuffer.size);
  _dec.start();
  Error ret = _indicesDecoder.ctx().init();
  if (ret != Error::OK) {
    return ret;
  }
  _ctx._hasOutlierResidualComponent = hasOutlierResidualComponent;
  _ctx._restrictedOutlierResidualComponent =
    restrictedOutlierResidualComponent;
  return Error::OK;
}

}  // namespace pmc
