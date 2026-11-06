/*
 * Copyright (c) 2023, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause Clear
 * License was not distributed with this source code in the LICENSE file, you
 * can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If the
 * Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */

#include <lib/private/pmHighLevelSyntax.hpp>

#include <lib/private/pmBitSerdes.hpp>
#include <lib/private/pmHighLevelSyntaxScanners.hpp>
#include <lib/public/pmc/pmCodec.hpp>

#include <algorithm>
#include <cstring>
#include <utility>

namespace pmc {

//============================================================================

constinit std::string_view VersionDataUnit::supportedVersion {""};

//============================================================================
// todo: replace this use of ByteBuffer with a BufferSpan.

template<typename... Args>
std::pair<Error, size_t>
parse(ByteBuffer buf, Args&&... args)
{
  if (!buf.data)
    return {Error::INPUT_BUFFER_INVALID_DATA_POINTER, 0};

  const uint8_t* start = buf.data + buf.size;
  const uint8_t* end = buf.data + buf.capacity;

  using StreamT = PaddedStreamIterator<const uint8_t*>;
  using BitStreamT = ByteStreamReader<StreamT>;
  BitDeserializer<BitStreamT> deserializer {start, end};

  if (auto err = hls::scan(deserializer, args...); err != Error::OK)
    return {err, 0};

  if (!deserializer.StreamT::good())
    return {Error::INPUT_BUFFER_OVERFLOW, 0};

  size_t size = std::distance(start, deserializer.StreamT::_it);
  return {Error::OK, size};
}

//---------------------------------------------------------------------------

[[nodiscard]] Error
HighLevelSyntaxReader::parseUnitHeader(
  const ByteBuffer& inputBuffer, DataUnitInfo& info)
{
  return parse(inputBuffer, info).first;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseVersionHeader(
  const ByteBuffer& inputBuffer, VersionDataUnit& vdu)
{
  return parse(inputBuffer, vdu).first;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseSequenceParameterSet(
  const ByteBuffer& inputBuffer, SequenceParameterSet& sps)
{
  return parse(inputBuffer, sps).first;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseGeometryParameterSet(
  const ByteBuffer& inputBuffer, GeometryParameterSet& gps)
{
  return parse(inputBuffer, gps).first;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseAttributeParameterSet(
  const ByteBuffer& inputBuffer, AttributeParameterSet& aps)
{
  return parse(inputBuffer, aps).first;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseGeometryMeshpartHeader(
  const ByteBuffer& inputBuffer,
  const SequenceParameterSet& sps,
  const GeometryParameterSet& gps,
  GeometryIntraMeshpartHeader& gmph,
  size_t& headerByteCount)
{
  auto [status, size] = parse(inputBuffer, sps, gps, gmph);
  headerByteCount = size;
  return status;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseSliceSizeTable(
  const ByteBuffer& inputBuffer,
  const GeometryIntraMeshpartHeader& gmph,
  SliceSizeTable& tbl)
{
  auto [status, size] = parse(inputBuffer, gmph, tbl);
  return status;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseGeometrySliceHeader(
  const ByteBuffer& inputBuffer,
  const SequenceParameterSet& sps,
  const GeometryIntraMeshpartHeader& gmph,
  GeometryIntraSliceHeader& gsh,
  size_t& headerByteCount)
{
  auto [status, size] = parse(inputBuffer, sps, gmph, gsh);
  headerByteCount = size;
  return status;
}

[[nodiscard]] Error
HighLevelSyntaxReader::parseAttributeMeshpartHeader(
  const ByteBuffer& inputBuffer,
  const SequenceParameterSet& sps,
  const AttributeParameterSet& aps,
  AttributeIntraMeshpartHeader& amph,
  size_t& headerByteCount)
{
  auto [status, size] = parse(inputBuffer, sps, aps, amph);
  headerByteCount = size;
  return status;
}

//===========================================================================

template<typename... Args>
[[nodiscard]] Error
writeWithDuh(ByteBuffer& buf, PayloadType type, Args&&... args)
{
  if (!buf.data)
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;

  // NB: skips over the hader (written afterwards)
  uint8_t* start = buf.data + buf.size + 5;
  uint8_t* end = buf.data + buf.capacity;

  using StreamT = BoundedOutputIterator<uint8_t*>;
  using BitStreamT = ByteStreamWriter<StreamT>;
  BitSerializer<BitStreamT> serializer {start, end};

  if (auto err = hls::scan(serializer, args...); err != Error::OK)
    return err;

  if (!serializer.StreamT::good())
    return Error::OUTPUT_BUFFER_OVERFLOW;

  size_t size = std::distance(start, serializer.StreamT::_it);
  HighLevelSyntaxWriter::writeUnitLengthHeader(size, buf);
  buf.data[buf.size] = static_cast<uint8_t>(type);
  buf.size += 5 + size;
  return Error::OK;
}

//---------------------------------------------------------------------------

template<typename... Args>
[[nodiscard]] Error
writeWithoutDuh(ByteBuffer& buf, Args&&... args)
{
  if (!buf.data)
    return Error::OUTPUT_BUFFER_INVALID_DATA_POINTER;

  uint8_t* start = buf.data + buf.size;
  uint8_t* end = buf.data + buf.capacity;

  using StreamT = BoundedOutputIterator<uint8_t*>;
  using BitStreamT = ByteStreamWriter<StreamT>;
  BitSerializer<BitStreamT> serializer {start, end};

  if (auto err = hls::scan(serializer, args...); err != Error::OK)
    return err;

  if (!serializer.StreamT::good())
    return Error::OUTPUT_BUFFER_OVERFLOW;

  buf.size += std::distance(start, serializer.StreamT::_it);
  return Error::OK;
}

//---------------------------------------------------------------------------

void
HighLevelSyntaxWriter::writeUnitLengthHeader(
  size_t payloadSize, ByteBuffer& outputBuffer)
{
  auto ptr = outputBuffer.data + outputBuffer.size;
  ptr[1] = static_cast<uint8_t>((payloadSize >> 24));
  ptr[2] = static_cast<uint8_t>((payloadSize >> 16));
  ptr[3] = static_cast<uint8_t>((payloadSize >> 8));
  ptr[4] = static_cast<uint8_t>((payloadSize >> 0));
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeVersionHeader(
  const VersionDataUnit& vdu, ByteBuffer& outputBuffer)
{
  return writeWithDuh(outputBuffer, PayloadType::VERSION, vdu);
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeSequenceParameterSet(
  const SequenceParameterSet& sps, ByteBuffer& outputBuffer)
{
  return writeWithDuh(outputBuffer, PayloadType::SEQUENCE_PARAMETER_SET, sps);
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeGeometryParameterSet(
  const GeometryParameterSet& gps, ByteBuffer& outputBuffer)
{
  return writeWithDuh(outputBuffer, PayloadType::GEOMETRY_PARAMETER_SET, gps);
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeAttributeParameterSet(
  const AttributeParameterSet& aps, ByteBuffer& outputBuffer)
{
  return writeWithDuh(outputBuffer, PayloadType::ATTRIBUTE_PARAMETER_SET, aps);
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeGeometryMeshpartHeader(
  const SequenceParameterSet& sps,
  const GeometryParameterSet& gps,
  const GeometryIntraMeshpartHeader& gmph,
  ByteBuffer& outputBuffer)
{
  return writeWithDuh(outputBuffer, PayloadType::GEOMETRY_I_MESHPART, sps, gps, gmph);
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeSliceSizeTable(
  const GeometryIntraMeshpartHeader& gmph,
  const SliceSizeTable& tbl,
  ByteBuffer& outputBuffer)
{
  return writeWithoutDuh(outputBuffer, gmph, tbl);
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeGeometrySliceHeader(
  const SequenceParameterSet& sps,
  const GeometryIntraMeshpartHeader& gmph,
  const GeometryIntraSliceHeader& gsh,
  ByteBuffer& outputBuffer)
{
  return writeWithoutDuh(outputBuffer, sps, gmph, gsh);
}

[[nodiscard]] Error
HighLevelSyntaxWriter::writeAttributeMeshpartHeader(
  const SequenceParameterSet& sps,
  const AttributeParameterSet& aps,
  const AttributeIntraMeshpartHeader& amph,
  ByteBuffer& outputBuffer)
{
  return writeWithDuh(outputBuffer, PayloadType::ATTRIBUTE_I_MESHPART, sps, aps, amph);
}

}  // namespace pmc
