/*
 * Copyright (c) 2024, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause Clear
 * License was not distributed with this source code in the LICENSE file, you
 * can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If the
 * Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */

#pragma once

#include <functional>

#include <pmc/pmCodec.hpp>

namespace pmc {

class Decoder {
 public:
  struct InspectionDelegate {
    ::std::function<Error(const GeometryMeshpartInfo &, bool &decode)>
        onInspectGeometryMeshpart;
    ::std::function<Error(const AttributeMeshpartInfo &, bool &decode)>
        onInspectAttributeMeshpart;
  };

  struct DecodingDelegate {
    ::std::function<Error(const GeometryMeshpartInfo &,
                        GeometryMeshpartBuffers &buffers)>
        onStartGeometryMeshpartDecoding;

    ::std::function<Error(const GeometryMeshpart &, size_t decodedByteCount)>
        onEndGeometryMeshpartDecoding;

    ::std::function<Error(const AttributeMeshpartInfo &,
                        const GeometryMeshpartInfo &,
                        AttributeMeshpartBuffers &buffers)>
        onStartAttributeMeshpartDecoding;

    ::std::function<Error(const AttributeMeshpart &, size_t decodedByteCount)>
        onEndAttributeMeshpartDecoding;
  };

 public:
  Decoder();
  Decoder(const Decoder &) = delete;
  Decoder &operator=(const Decoder &) = delete;
  ~Decoder();

  /**
   * Inspect bitstream.
   *
   * @param bitstream Byte array containing the encoded bitstream.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK), or not.
   */
  Error inspect(const ByteBuffer &bitstream,
                const InspectionDelegate &delegate);

  /**
   * Decode bitstream.
   *
   * @param bitstream Byte array containing the encoded bitstream.
   *
   * @return Error code indicating whether the operation was successful (i.e.,
   * Error::OK), or not.
   */
  Error decode(const ByteBuffer &bitstream, const DecodingDelegate &delegate);

 private:
  class Impl;
  ::std::unique_ptr<Impl> _impl;
};

}  // namespace pmc
