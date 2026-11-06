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

#include <lib/private/attribute/pmAttributeArithmeticEncoder.hpp>

namespace pmc {

Error
AttributeArithmeticEncoder::start(
  const int32_t totalNumCodedComponents,
  ByteBuffer& outputBuffer,
  const bool hasOutlierResidualComponent,
  const int32_t restrictedOutlierResidualComponent)
{
  if (outputBuffer.data == nullptr) {
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;
  }
  _dim = totalNumCodedComponents;
  _subDim = 0;
  _enc.setBuffer(
    uint32_t(outputBuffer.capacity - outputBuffer.size),
    outputBuffer.data + outputBuffer.size);
  _enc.start();
  Error ret = _indicesEncoder.ctx().init();
  if (ret != Error::OK) {
    return ret;
  }
  _ctx._hasOutlierResidualComponent = hasOutlierResidualComponent;
  _ctx._restrictedOutlierResidualComponent =
    restrictedOutlierResidualComponent;

  return Error::OK;
}

Error
AttributeArithmeticEncoder::stop(ByteBuffer& outputBuffer)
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
