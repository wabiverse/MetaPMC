#pragma once

#include <lib/public/pmc/pmTypesAndConstants.hpp>
#include <lib/private/pmCodecPrivate.hpp>

#include <cassert>
#include <cstdint>
#include <cstdlib>

namespace pmc {

//============================================================================

struct ArithmeticContext {
  // The modelled probability;
  uint16_t _probability = 0x8000;  // p=0.5
  uint16_t _count = 0;

  operator uint32_t() const { return _probability; }

  // Set probability to 1/2;
  void reset() noexcept
  {
    _probability = 0x8000;
    _count = 0;
  }

  // Update the probability model according to the bin value.
  // Returns the old probability model value.
  ArithmeticContext update(bool value) noexcept;

  // returns 1024 * number of bits
  int32_t estimateBits(const bool bit) const noexcept;
};

//---------------------------------------------------------------------------

inline ArithmeticContext
ArithmeticContext::update(bool value) noexcept
{
  auto old = *this;

  const int rate = 3 + (_count >> 4);

  if (value)
    _probability -= _probability >> rate;
  else
    _probability += (65536 - _probability) >> rate;

  _count += _count < 32;  // allow _count to go up to 32

  return old;
}

//---------------------------------------------------------------------------

inline int32_t
ArithmeticContext::estimateBits(const bool bit) const noexcept
{
  // 1024 * -log2(x/64)
  const int16_t LUT[17] = {6144, 4096, 3072, 2473, 2048, 1718,
                           1449, 1221, 1024, 850,  694,  554,
                           425,  307,  197,  95,   0};
  const auto index =
    (bit ? (1 << 16) - int32_t(_probability) : _probability) + 2048;
  return LUT[index >> 12];
}

//============================================================================

class ArithmeticEncoder {
public:
  ArithmeticEncoder();
  ArithmeticEncoder(const ArithmeticEncoder&) = delete;
  ArithmeticEncoder(ArithmeticEncoder&&) = delete;
  ArithmeticEncoder& operator=(const ArithmeticEncoder&) = delete;
  ArithmeticEncoder& operator=(ArithmeticEncoder&&) = delete;

  void setBuffer(uint32_t size, uint8_t* buff) noexcept;

  // The error state after calling stop().
  Error status() const noexcept { return _status; }

  // Initializes the internal state.
  void start() noexcept;

  // Returns the length of the AEC stream in bytes.
  uint32_t stop() noexcept;

  // Encodes a single equi-probable, bypass bin.
  void encode(const bool bit) noexcept;

  // Encodes a single bin, updating its probability model.
  void encode(const bool value, ArithmeticContext& model) noexcept;

protected:
  // Encodes a single bin without updating the probability model.
  void updateRange(const bool value, ArithmeticContext probability) noexcept;

  // Renormalizes the coding interval, outputing any resolved bits
  // precondition: _rangeSize <= 0x4000
  void renormalizeAndOutput() noexcept;

public:
  template<size_t NumCtx>
  void encodeTruncatedUnary(
    int32_t symbol,
    int32_t maxSymbol,
    ArithmeticContext (&modelUnary)[NumCtx]) noexcept;

  void encodeExpGolomb(const int32_t symbol, const int32_t k) noexcept;
  void encodeExpGolomb(
    uint32_t symbol,
    int32_t k,
    ArithmeticContext* model,
    size_t numCtx) noexcept;

protected:
  void encodeTruncatedUnary(
    int32_t symbol,
    int32_t maxSymbol,
    ArithmeticContext modelUnary[],
    size_t numCtx) noexcept;

private:
  uint32_t _rangeLow;
  uint32_t _rangeSize;

  int32_t _pendingOutput;
  int32_t _carry;

  uint32_t _bufferLen;
  uint8_t* _bufferIt = nullptr;
  uint8_t* _bufferEnd = nullptr;

  Error _status;
};

//----------------------------------------------------------------------------

inline void
ArithmeticEncoder::encode(const bool bit) noexcept
{
  updateRange(bit, {});
}

//----------------------------------------------------------------------------

inline void
ArithmeticEncoder::encode(const bool value, ArithmeticContext& model) noexcept
{
  updateRange(value, model.update(value));
}

//----------------------------------------------------------------------------

inline void
ArithmeticEncoder::updateRange(
  const bool value, ArithmeticContext probability) noexcept
{
  uint32_t subrangeSize = (_rangeSize * probability) >> 16;

  if (!value) {
    _rangeSize = subrangeSize;
  } else {
    _rangeLow += subrangeSize;
    _rangeSize -= subrangeSize;
  }

  if (_rangeSize <= 0x4000)
    renormalizeAndOutput();
}

//----------------------------------------------------------------------------

template<size_t NumCtx>
void
ArithmeticEncoder::encodeTruncatedUnary(
  int32_t symbol,
  int32_t maxSymbol,
  ArithmeticContext (&modelUnary)[NumCtx]) noexcept
{
  static_assert(NumCtx > 0, "Must have at least one context");
  encodeTruncatedUnary(symbol, maxSymbol, modelUnary, NumCtx);
}

//----------------------------------------------------------------------------

inline void
ArithmeticEncoder::encodeExpGolomb(int32_t symbol, int32_t k) noexcept
{
  ArithmeticContext model;
  encodeExpGolomb(symbol, k, &model, 1);
}

//============================================================================

class ArithmeticDecoder {
public:
  ArithmeticDecoder();
  ArithmeticDecoder(const ArithmeticDecoder&) = delete;
  ArithmeticDecoder(ArithmeticDecoder&&) = delete;
  ArithmeticDecoder& operator=(const ArithmeticDecoder&) = delete;
  ArithmeticDecoder& operator=(ArithmeticDecoder&&) = delete;

  void setBuffer(uint32_t size, const uint8_t* buffer) noexcept;

  // Initialize internal state prior to starting decoding.
  // Precondition: buffer has been set prior to call.
  void start() noexcept;

  // Decode a single equi-probable, bypass bin.
  bool decode() noexcept;

  // Decodes a single bin, updating its probability model.
  bool decode(ArithmeticContext& model) noexcept;

  // Flushes the decoder to synchronise with complete encoded stream.
  const uint8_t* stop() noexcept;

protected:
  // Decodes a single bin without updating its probability model.
  bool decodeUpdateRange(ArithmeticContext probability) noexcept;

  // Renormalizes the coding interval, reading input as neseccary.
  // precondition: rangeSize <= 0x40000000
  std::tuple<uint32_t, uint32_t>
  renormalize(uint32_t rangeSize, uint32_t codeMinusRangeLow) noexcept;

public:
  template<size_t NumCtx>
  int32_t decodeTruncatedUnary(
    int32_t maxSymbol, ArithmeticContext (&modelUnary)[NumCtx]) noexcept;

  int32_t decodeExpGolomb(const int32_t k) noexcept;
  int32_t decodeExpGolomb(
    int32_t k, ArithmeticContext modelUnary[], size_t numCtx) noexcept;

protected:
  int32_t decodeTruncatedUnary(
    int32_t maxSymbol, ArithmeticContext modelUnary[], size_t numCtx) noexcept;

private:
  const uint8_t* _bufferIt = nullptr;
  const uint8_t* _bufferEnd = nullptr;
  int32_t _remainingInput;

  uint32_t _codeMinusRangeLow;
  uint32_t _rangeSize;
};

//----------------------------------------------------------------------------

inline bool
ArithmeticDecoder::decode() noexcept
{
  return decodeUpdateRange({});
}

//----------------------------------------------------------------------------

inline bool
ArithmeticDecoder::decode(ArithmeticContext& model) noexcept
{
  bool bin = decodeUpdateRange(model);
  model.update(bin);
  return bin;
}

//----------------------------------------------------------------------------

inline bool
ArithmeticDecoder::decodeUpdateRange(ArithmeticContext probability) noexcept
{
  auto [rangeSize, codeMinusRangeLow] = [&]() {
    if (_rangeSize > 0x40000000)
      return std::tuple {_rangeSize, _codeMinusRangeLow};
    return renormalize(_rangeSize, _codeMinusRangeLow);
  }();

  uint32_t subrangeSize = ((rangeSize >> 16) * probability) & 0xFFFF0000;

  auto value = (codeMinusRangeLow >= subrangeSize);
  if (value) {
    _codeMinusRangeLow = codeMinusRangeLow - subrangeSize;
    _rangeSize = rangeSize - subrangeSize;
  } else {
    _codeMinusRangeLow = codeMinusRangeLow;
    _rangeSize = subrangeSize;
  }

  return value;
}

//----------------------------------------------------------------------------

template<size_t NumCtx>
int32_t
ArithmeticDecoder::decodeTruncatedUnary(
  int32_t maxSymbol, ArithmeticContext (&modelUnary)[NumCtx]) noexcept
{
  static_assert(NumCtx > 0, "Must have at least one context");
  return decodeTruncatedUnary(maxSymbol, modelUnary, NumCtx);
}

//----------------------------------------------------------------------------

inline int32_t
ArithmeticDecoder::decodeExpGolomb(const int32_t k) noexcept
{
  ArithmeticContext model;
  return decodeExpGolomb(k, &model, 1);
}

//============================================================================

int32_t estimateExpGolombBits(
  uint32_t symbol,
  int32_t k,
  const ArithmeticContext* model,
  int numModels) noexcept;

//----------------------------------------------------------------------------

inline int32_t
estimateExpGolombBits(uint32_t symbol, int32_t k) noexcept
{
  assert(symbol >= 0);
  ArithmeticContext ctx;
  return estimateExpGolombBits(uint32_t(symbol), k, &ctx, 1);
}

//============================================================================

}  // namespace pmc
