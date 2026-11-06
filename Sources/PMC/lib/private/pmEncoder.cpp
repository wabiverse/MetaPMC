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

#include <lib/public/pmc/pmEncoder.hpp>

#include <lib/private/pmEncoderImpl.hpp>

namespace pmc {

Encoder::Encoder() : _impl(new Impl)
{}

Encoder::~Encoder() = default;

size_t
Encoder::estimateMaxEncodedSize(
  const GeometryMeshpart& geometry, const GeometryEncodingParameters& params)
{
  return Impl::estimateMaxEncodedSize(geometry, params);
}

size_t
Encoder::estimateMaxEncodedSize(
  const AttributeMeshpart& attribute, const AttributeEncodingParameters& params)
{
  return Impl::estimateMaxEncodedSize(attribute, params);
}

Error
Encoder::encode(
  const GeometryMeshpart& geometry,
  ByteBuffer& outputBuffer,
  const GeometryEncodingParameters& params)
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->encode(geometry, outputBuffer, params);
}

Error
Encoder::configure(const GeometryInfo& geometryInfo)
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->configure(geometryInfo);
}

Error
Encoder::setProfile(int profileId)
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->setProfile(profileId);
}

Error
Encoder::encode(
  const AttributeMeshpart& attributeMeshpart,
  ByteBuffer& outputBuffer,
  const AttributeEncodingParameters& params)
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->encode(attributeMeshpart, outputBuffer, params);
}

Error
Encoder::configure(const AttributeInfo& attributeInfo)
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->configure(attributeInfo);
}

Error
Encoder::computeGeometryBuffersAfterDecoding(
  GeometryMeshpartBuffers& buffers) const
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->computeGeometryBuffersAfterDecoding(buffers);
}

const int32_t*
Encoder::vertexIndicesAfterDecoding() const
{
  if (!_impl) {
    return nullptr;
  }
  return _impl->vertexIndicesAfterDecoding();
}

const int32_t*
Encoder::faceIndicesAfterDecoding() const
{
  if (!_impl) {
    return nullptr;
  }
  return _impl->faceIndicesAfterDecoding();
}

const int32_t*
Encoder::faceIndicesRotationsAfterDecoding() const
{
  if (!_impl) {
    return nullptr;
  }
  return _impl->faceIndicesRotationsAfterDecoding();
}

const int32_t*
Encoder::attributeIndicesAfterDecoding(const AttributeMeshpartInfo& info) const
{
  if (!_impl) {
    return nullptr;
  }
  return _impl->attributeIndicesAfterDecoding(info);
}

Error
Encoder::computeAttributeBuffersAfterDecoding(
  const AttributeMeshpartInfo& info, AttributeMeshpartBuffers& buffers) const
{
  if (!_impl) {
    return Error::STATE_ERROR;
  }
  return _impl->computeAttributeBuffersAfterDecoding(info, buffers);
}

}  // namespace pmc
