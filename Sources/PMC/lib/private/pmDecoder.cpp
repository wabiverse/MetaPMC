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

#include <lib/public/pmc/pmDecoder.hpp>

#include <lib/private/pmDecoderImpl.hpp>

namespace pmc {

Decoder::Decoder() : _impl(new Impl)
{}

Decoder::~Decoder() = default;

Error
Decoder::inspect(
  const ByteBuffer& bitstream, const InspectionDelegate& delegate)
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->inspect(bitstream, delegate);
}

Error
Decoder::decode(const ByteBuffer& bitstream, const DecodingDelegate& delegate)
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->decode(bitstream, delegate);
}
}  // namespace pmc
