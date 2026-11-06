#include <lib/private/pmArithmeticCodec.hpp>

namespace pmc {

//============================================================================

ArithmeticEncoder::ArithmeticEncoder() = default;

//---------------------------------------------------------------------------

void
ArithmeticEncoder::setBuffer(uint32_t size, uint8_t* buff) noexcept
{
  _bufferLen = size;
  _bufferIt = buff;
  _bufferEnd = buff + size;
}

//----------------------------------------------------------------------------

void
ArithmeticEncoder::start() noexcept
{
  _status = Error::OK;
  _rangeLow = 0;
  _rangeSize = 0xffff;
  _pendingOutput = 0;
  _carry = 0;
}

//---------------------------------------------------------------------------

uint32_t
ArithmeticEncoder::stop() noexcept
{
  if (_bufferIt + _carry + 3 > _bufferEnd) {
    _status = Error::OUTPUT_BUFFER_OVERFLOW;
    return 0;
  }

  uint32_t i;
  for (i = 0; i < 16; i++) {
    if ((_rangeLow | ((1u << (i + 1u)) - 1u)) > _rangeSize - 1u)
      break;
  }
  _rangeLow |= (1u << i) - 1u;
  _rangeLow <<= 8 - _pendingOutput;
  _rangeLow |= (1u << (8 - _pendingOutput)) - 1;

  uint8_t resolvedCarry = 0xff;
  if (_rangeLow >= (1 << 24)) {
    _bufferIt[-1]++;
    resolvedCarry = 0x00;
  }
  for (; _carry; _carry--)
    *_bufferIt++ = resolvedCarry;

  *_bufferIt++ = uint8_t(_rangeLow >> 16);
  *_bufferIt++ = uint8_t(_rangeLow >> 8);
  if (_pendingOutput)
    *_bufferIt++ = uint8_t(_rangeLow >> 0);

  auto bufferStart = _bufferEnd - _bufferLen;
  return uint32_t(_bufferIt - bufferStart);
}

//---------------------------------------------------------------------------

void
ArithmeticEncoder::renormalizeAndOutput() noexcept
{
  do {
    _rangeLow <<= 1;
    _rangeSize <<= 1;
    _pendingOutput++;

    if (_pendingOutput == 8) {
      _pendingOutput = 0;

      // Buffer full.  This will be detected again at stop()
      if (_bufferIt + _carry + 1 > _bufferEnd)
        return;

      const uint32_t rangeLow = _rangeLow;
      const uint32_t rangeEnd = rangeLow + _rangeSize;
      _rangeLow &= 0xffff;

      if (rangeLow < (1 << 24) && rangeEnd >= (1 << 24)) {
        _carry++;
        continue;
      }

      uint8_t resolvedCarry = 0xff;
      if (rangeLow >= (1 << 24)) {
        _bufferIt[-1]++;
        resolvedCarry = 0x00;
      }
      for (; _carry; _carry--)
        *_bufferIt++ = resolvedCarry;

      *_bufferIt++ = uint8_t(rangeLow >> 16);
    }
  } while (_rangeSize <= 0x4000);
}

//============================================================================

void
ArithmeticEncoder::encodeTruncatedUnary(
  int32_t symbol,
  int32_t maxSymbol,
  ArithmeticContext modelUnary[],
  size_t numCtx) noexcept
{
  assert(symbol >= 0 && symbol <= maxSymbol);
  const int32_t numBins = std::min(symbol + 1, maxSymbol);
  for (int32_t i = 0; i < numBins; i++) {
    encode(i == symbol, modelUnary[std::min<size_t>(numCtx - 1, i)]);
  }
}

//----------------------------------------------------------------------------

void
ArithmeticEncoder::encodeExpGolomb(
  uint32_t symbol,
  int32_t k,
  ArithmeticContext modelUnary[],
  size_t numCtx) noexcept
{
  assert(k >= 0);
  int32_t p = xtd::bit_width(uint32_t((symbol >> k) + 1)) - 1;
  encodeTruncatedUnary(p, 31 - k, modelUnary, numCtx);
  symbol += 1 << k;
  k += p;
  symbol -= 1 << k;

  while (k--) {
    encode((symbol >> k) & 1);
  }
}

//============================================================================

ArithmeticDecoder::ArithmeticDecoder() = default;

//----------------------------------------------------------------------------

void
ArithmeticDecoder::setBuffer(uint32_t size, const uint8_t* buffer) noexcept
{
  _bufferIt = buffer;
  _bufferEnd = buffer + size;
}

//---------------------------------------------------------------------------

void
ArithmeticDecoder::start() noexcept
{
  _codeMinusRangeLow = 0;
  _rangeSize = 0xffff0000;
  _remainingInput = 16;

  _codeMinusRangeLow = 0;
  for (int i = 0; i < 4; i++) {
    _codeMinusRangeLow <<= 8;
    _codeMinusRangeLow |= _bufferIt != _bufferEnd ? *_bufferIt++ : 0xffu;
  }
}

//---------------------------------------------------------------------------

const uint8_t*
ArithmeticDecoder::stop() noexcept
{
  // Renormalize
  while (_rangeSize <= 0x40000000) {
    _rangeSize <<= 1;

    if (!--_remainingInput) {
      _bufferIt++;
      _remainingInput = 8;
    }
  }

  for (; _remainingInput >= 8; _remainingInput -= 8)
    _bufferIt--;

  return _bufferIt;
}

//---------------------------------------------------------------------------

std::tuple<uint32_t, uint32_t>
ArithmeticDecoder::renormalize(
  uint32_t rangeSize, uint32_t codeMinusRangeLow) noexcept
{
  do {
    rangeSize <<= 1;
    codeMinusRangeLow <<= 1;

    if (!--_remainingInput) {
      if (_bufferIt != _bufferEnd) {
        codeMinusRangeLow |= uint32_t(*_bufferIt++ << 8);
      } else {
        codeMinusRangeLow |= 0xff00;
      }

      if (_bufferIt != _bufferEnd) {
        codeMinusRangeLow |= uint32_t(*_bufferIt++);
      } else {
        codeMinusRangeLow |= 0xff;
      }

      _remainingInput = 16;
    }
  } while (rangeSize <= 0x40000000);

  return {rangeSize, codeMinusRangeLow};
}

//----------------------------------------------------------------------------

int32_t
ArithmeticDecoder::decodeTruncatedUnary(
  int32_t maxSymbol, ArithmeticContext modelUnary[], size_t numCtx) noexcept
{
  int32_t symbol = 0;
  bool bit = false;
  while (!bit && symbol < maxSymbol) {
    bit = decode(modelUnary[std::min<size_t>(numCtx - 1, symbol)]);
    symbol += bit ? 0 : 1;
  }
  return symbol;
}

//----------------------------------------------------------------------------

int32_t
ArithmeticDecoder::decodeExpGolomb(
  int32_t k, ArithmeticContext modelUnary[], size_t numCtx) noexcept
{
  assert(k >= 0 && k <= 31);

  int32_t prefix = -(1 << k);
  // The use of truncated unary prevents spinning for a long time if there is
  // a corrupt stream
  k += decodeTruncatedUnary(31 - k, modelUnary, numCtx);
  prefix += (1 << k);

  int32_t suffix = 0;
  while (k--) {
    suffix |= (decode() << k);
  }
  return prefix + suffix;
}

//============================================================================

int32_t
estimateExpGolombBits(
  uint32_t symbol,
  int32_t k,
  const ArithmeticContext* model,
  int numModels) noexcept
{
  assert(k >= 0);
  int32_t bits = 0;

  int32_t p = xtd::bit_width(uint32_t((symbol >> k) + 1)) - 1;
  const int32_t numBins = std::min(p + 1, 31 - k);

  for (int32_t i = 0; i < numBins; i++) {
    bits += model[std::min<size_t>(numModels - 1, i)].estimateBits(i == p);
  }

  k += p;
  bits += k << 10;

  return bits;
}

//============================================================================

}  // namespace pmc
