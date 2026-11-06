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

#pragma once

#include <lib/private/pmArithmeticCodec.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

template<int32_t sizeLog2, int32_t numGolombCtx = 1>
struct ACExpGolombContext {
  static_assert(sizeLog2 > 0 && sizeLog2 <= 4, "size between 0 and 4");
  static_assert(numGolombCtx > 0, "must have at least one Golomb context");

  void init(
    int32_t sz,
    int32_t expGolombOrder0 = sizeLog2 - 1,
    ArithmeticContext c0 = ArithmeticContext())
  {
    size = sz;
    // Two zero contexts for each component except the first one.
    const size_t numIsZeroContexts = 2 * size - 1;
    isZeroCtx.assign(numIsZeroContexts, c0);
    isAbsOneCtx.assign(size, c0);
    signCtx.assign(size, c0);
    acCtx.assign(size * ipower2(sizeLog2), c0);
    expGolombCtx.assign(size * numGolombCtx, c0);
    expGolombOrder = std::max(expGolombOrder0, 0);
  }

  void dump(LogStream& log) const
  {
    log << "\t isZeroCtx = ";
    for (const auto& ctx : isZeroCtx) {
      log << ctx._probability << ' ';
    }
    log << '\n';

    log << "\t isAbsOneCtx = ";
    for (const auto& ctx : isAbsOneCtx) {
      log << ctx._probability << ' ';
    }
    log << '\n';

    log << "\t signCtx = ";
    for (const auto& ctx : signCtx) {
      log << ctx._probability << ' ';
    }
    log << '\n';

    log << "\t acCtx = ";
    for (const auto& ctx : acCtx) {
      log << ctx._probability << ' ';
    }
    log << '\n';

    log << "\t expGolombCtx = ";
    for (const auto& ctx : expGolombCtx) {
      log << ctx._probability << ' ';
    }
    log << '\n';

    log << "\t expGolombOrder = " << expGolombOrder;
    log << '\n';
  }

  std::vector<ArithmeticContext> isZeroCtx;
  std::vector<ArithmeticContext> isAbsOneCtx;
  std::vector<ArithmeticContext> signCtx;
  std::vector<ArithmeticContext> acCtx;
  std::vector<ArithmeticContext> expGolombCtx;
  int32_t expGolombOrder;
  int32_t size {0};
  bool hasOutlierComponent = false;
  int32_t restrictedOutlierComponent = -1;
};

// Returns the index of isZeroCtx.
inline int32_t
getIsZeroContextIndex(const int32_t component, const int32_t numZeros)
{
  if (component == 0)
    return 0;
  const int32_t offset = (numZeros == component) ? 1 : 0;
  return 2 * component + offset - 1;
}

template<int32_t sizeLog2, int32_t numGolombCtx>
bool
isOutlierComponent(
  const int32_t c,
  const int32_t* const values,
  const bool* const outliers,
  const ACExpGolombContext<sizeLog2, numGolombCtx>& ctx)
{
  if (!ctx.hasOutlierComponent) {
    // This component is not an outlier because this context instance has no
    // outlier support.
    return false;
  }
  if (c == ctx.restrictedOutlierComponent) {
    // This component is prohibited from being an outlier.
    return false;
  }
  if (outliers && outliers[c]) {
    // This component is an outlier because it was explicitly marked so.
    return true;
  }
  if (ctx.restrictedOutlierComponent != -2) {
    // TODO: Unify with GeometryArithmeticCodingContext::kHighGroupCtxThr.
    constexpr auto kHighGroupCtxThr = 3;
    for (int32_t j = 0; j < c; ++j) {
      if (std::abs(values[j]) >= kHighGroupCtxThr) {
        // This component is an outlier because its sibling component is large.
        return true;
      }
    }
  }
  return false;
}

template<int32_t sizeLog2, int32_t numGolombCtx>
int32_t
estimateACExpGolombBitsVec(
  const int32_t* const values,
  const int numComponents,
  const ACExpGolombContext<sizeLog2, numGolombCtx>& ctx,
  const bool signedInt = true,
  const bool* const outliers = nullptr)
{
  int32_t bits = 0;
  int32_t numZeros = 0;
  const int32_t nc = ctx.hasOutlierComponent ? ctx.size - 1 : ctx.size;
  for (int32_t c = 0; c < numComponents; ++c) {
    auto symbol = values[c];

    // The symbol may be encoded into the last component slot as an outlier.
    const auto k = isOutlierComponent(c, values, outliers, ctx) ? nc : c;

    bits +=
      estimateACExpGolombBitsScalar(symbol, ctx, k, 0, signedInt, numZeros);
    numZeros += symbol == 0;
  }
  return bits;
}

template<int32_t sizeLog2, int32_t numGolombCtx>
int32_t
estimateACExpGolombBitsScalar(
  const int32_t value,
  const ACExpGolombContext<sizeLog2, numGolombCtx>& ctx,
  int32_t component,
  const int32_t previousSign = 0,
  const bool signedInt = true,
  const int32_t numZeros = 0)
{
  int32_t bits = 0;
  auto symbol = value;
  // is value == 0
  bits +=
    ctx.isZeroCtx[getIsZeroContextIndex(component, numZeros)].estimateBits(
      symbol == 0);
  if (symbol == 0) {
    return bits;
  }
  // sign
  if (signedInt) {
    int32_t sign = symbol < 0;
    bits += ctx.signCtx[component].estimateBits(sign ^ previousSign);
    symbol = std::abs(symbol);
  }
  // is abs(value]) == 1
  bits += ctx.isAbsOneCtx[component].estimateBits(symbol == 1);
  if (symbol == 1) {
    return bits;
  }
  // abs(value) >= 2
  symbol -= 2;
  const auto* const acCtx = ctx.acCtx.data() + (component << sizeLog2);
  const auto* const expGolombCtx =
    ctx.expGolombCtx.data() + numGolombCtx * component;

  bits += estimateACExpGolombBits<sizeLog2>(
    symbol, ctx.expGolombOrder, acCtx, expGolombCtx, numGolombCtx);

  return bits;
}

template<int32_t sizeLog2>
int32_t
estimateACExpGolombBits(
  const int32_t symbol,
  const int32_t expGolombOrder,
  const ArithmeticContext* const acCtxs,
  const ArithmeticContext* expGolombCtx,
  const int32_t numGolombCtx)
{
  assert(symbol >= 0);
  int32_t bits = 0;
  constexpr auto maxACValue = ipower2minus1(sizeLog2);
  bits += estimateACBits<sizeLog2>(std::min<int32_t>(symbol, maxACValue), acCtxs);
  if (symbol >= maxACValue) {
    bits += estimateExpGolombBits(
      uint32_t(symbol - maxACValue), expGolombOrder, expGolombCtx,
      numGolombCtx);
  }
  return bits;
}

template<int32_t sizeLog2>
int32_t
estimateACBits(const int32_t symbol, const ArithmeticContext* const acCtxs)
{
  assert(symbol >= 0 && symbol < ipower2(sizeLog2));
  int32_t bits = 0;
  for (int32_t i = 0, j = sizeLog2 - 1; i < sizeLog2; ++i, --j) {
    bits += acCtxs[ipower2minus1(i) + (symbol >> (j + 1))].estimateBits(
      (symbol >> j) & 1);
  }
  return bits;
}

inline void
encodeAC(
  const int32_t symbol,
  ArithmeticContext* const acCtxs,
  const int32_t sizeLog2,
  ArithmeticEncoder& enc)
{
  assert(symbol >= 0 && symbol < ipower2(sizeLog2));
  for (int32_t i = 0, j = sizeLog2 - 1; i < sizeLog2; ++i, --j) {
    enc.encode(
      (symbol >> j) & 1, acCtxs[ipower2minus1(i) + (symbol >> (j + 1))]);
  }
}

inline void
encodeACG(
  const int32_t size,
  const int32_t symbol,
  ArithmeticContext* const acCtxs,
  ArithmeticEncoder& enc)
{
  const auto sizeLog2 = xtd::bit_width(uint64_t(size - 1));
  size_t offset = 0;
  for (int32_t i = 0, j = sizeLog2 - 1; i < sizeLog2; ++i, --j) {
    if (((symbol >> (j + 1)) << (j + 1)) + (1 << j) < size) {
      enc.encode((symbol >> j) & 1, acCtxs[offset + (symbol >> (j + 1))]);
    }
    offset = 2 * offset + (((size - 1) >> j) & 1);
  }
}

inline void
encodeACGR(
  const int32_t size,
  const int32_t symbol,
  ArithmeticContext* const acCtxs,
  ArithmeticEncoder& enc)
{
  encodeACG(size, size - 1 - symbol, acCtxs, enc);
}

inline void
encodeACExpGolomb(
  const int32_t symbol,
  const int32_t expGolombOrder,
  ArithmeticContext* const acCtxs,
  const int32_t sizeLog2,
  ArithmeticContext* expGolombCtx,
  const int32_t numGolombCtx,
  ArithmeticEncoder& enc)
{
  assert(symbol >= 0);
  const auto maxACValue = int32_t(ipower2minus1(sizeLog2));
  encodeAC(std::min(symbol, maxACValue), acCtxs, sizeLog2, enc);
  if (symbol >= maxACValue) {
    enc.encodeExpGolomb(
      symbol - maxACValue, expGolombOrder, expGolombCtx, numGolombCtx);
  }
}

template<int32_t sizeLog2, int32_t numGolombCtx>
void
encodeACExpGolombVec(
  const int32_t* const values,
  const int32_t numComponents,
  ACExpGolombContext<sizeLog2, numGolombCtx>& ctx,
  ArithmeticEncoder& enc,
  const bool signedInt = true,
  const bool* const outliers = nullptr)
{
  assert(values != nullptr);
  int32_t numZeros = 0;
  const int32_t nc = ctx.hasOutlierComponent ? ctx.size - 1 : ctx.size;
  for (int32_t c = 0; c < numComponents; ++c) {
    // The symbol may be encoded into the last component slot as an outlier.
    const auto k = isOutlierComponent(c, values, outliers, ctx) ? nc : c;

    encodeACExpGolombScalar(values[c], ctx, k, enc, 0, signedInt, numZeros);
    numZeros += values[c] == 0;
  }
}

template<int32_t sizeLog2, int32_t numGolombCtx>
void
encodeACExpGolombScalar(
  const int32_t value,
  ACExpGolombContext<sizeLog2, numGolombCtx>& ctx,
  int32_t component,
  ArithmeticEncoder& enc,
  const int32_t previousSign = 0,
  const bool signedInt = true,
  const int32_t numZeros = 0)
{
  auto symbol = value;
  // is value == 0
  enc.encode(
    symbol == 0, ctx.isZeroCtx[getIsZeroContextIndex(component, numZeros)]);
  if (symbol == 0) {
    return;
  }

  // sign
  if (signedInt) {
    int32_t sign = symbol < 0;
    enc.encode(sign ^ previousSign, ctx.signCtx[component]);
    symbol = std::abs(symbol);
  }

  // is abs(value) == 1
  enc.encode(symbol == 1, ctx.isAbsOneCtx[component]);
  if (symbol == 1) {
    return;
  }

  // abs(value) >= 2
  auto* const acCtx = ctx.acCtx.data() + (component << sizeLog2);
  auto* const expGolombCtx =
    ctx.expGolombCtx.data() + numGolombCtx * component;
  encodeACExpGolomb(
    symbol - 2, ctx.expGolombOrder, acCtx, sizeLog2, expGolombCtx,
    numGolombCtx, enc);
}

inline int32_t
decodeAC(
  ArithmeticContext* const acCtxs,
  const int32_t sizeLog2,
  ArithmeticDecoder& dec)
{
  int32_t symbol = 0;
  for (int32_t i = 0, j = sizeLog2 - 1; i < sizeLog2; ++i, --j) {
    symbol += (dec.decode(acCtxs[ipower2minus1(i) + (symbol >> (j + 1))]))
      << j;
  }
  return symbol;
}

inline int32_t
decodeACG(
  int32_t size, ArithmeticContext* const acCtxs, ArithmeticDecoder& dec)
{
  int32_t symbol = 0;
  const auto sizeLog2 = xtd::bit_width(uint64_t(size - 1));
  size_t offset = 0;
  for (int32_t i = 0, j = sizeLog2 - 1; i < sizeLog2; ++i, --j) {
    if (symbol + (1 << j) < size) {
      symbol += (dec.decode(acCtxs[offset + (symbol >> (j + 1))])) << j;
    }
    offset = 2 * offset + (((size - 1) >> j) & 1);
  }
  return symbol;
}

inline int32_t
decodeACGR(
  int32_t size, ArithmeticContext* const acCtxs, ArithmeticDecoder& dec)
{
  return size - 1 - decodeACG(size, acCtxs, dec);
}

inline int32_t
decodeACExpGolomb(
  const int32_t expGolombOrder,
  ArithmeticContext* const acCtxs,
  const int32_t sizeLog2,
  ArithmeticContext* const expGolombCtx,
  const size_t numGolombCtx,
  ArithmeticDecoder& dec)
{
  int32_t symbol = decodeAC(acCtxs, sizeLog2, dec);
  const auto maxACValue = int32_t(ipower2minus1(sizeLog2));
  if (symbol == maxACValue) {
    symbol += dec.decodeExpGolomb(expGolombOrder, expGolombCtx, numGolombCtx);
  }
  return symbol;
}

template<int32_t sizeLog2, int32_t numGolombCtx>
void
decodeACExpGolombVec(
  int32_t* const values,
  const int32_t numComponents,
  ACExpGolombContext<sizeLog2, numGolombCtx>& ctx,
  ArithmeticDecoder& dec,
  const bool signedInt = true,
  const bool* const outliers = nullptr)
{
  int32_t numZeros = 0;
  const int32_t nc = ctx.hasOutlierComponent ? ctx.size - 1 : ctx.size;
  for (int32_t c = 0; c < numComponents; ++c) {
    // The symbol may be decoded from the last component slot as an outlier.
    const auto k = isOutlierComponent(c, values, outliers, ctx) ? nc : c;

    decodeACExpGolombScalar(values[c], ctx, k, dec, 0, signedInt, numZeros);
    numZeros += values[c] == 0;
  }
}

template<int32_t sizeLog2, int32_t numGolombCtx>
void
decodeACExpGolombScalar(
  int32_t& value,
  ACExpGolombContext<sizeLog2, numGolombCtx>& ctx,
  int32_t component,
  ArithmeticDecoder& dec,
  const int32_t previousSign = 0,
  const bool signedInt = true,
  const int32_t numZeros = 0)
{
  // is value == 0
  if (dec.decode(ctx.isZeroCtx[getIsZeroContextIndex(component, numZeros)])) {
    value = 0;
    return;
  }
  // sign
  const auto sign = signedInt
    ? previousSign ^ dec.decode(ctx.signCtx[component])
    : 0;
  // is abs(value) == 1
  const auto isAbsOne = dec.decode(ctx.isAbsOneCtx[component]);
  int32_t symbol;
  if (isAbsOne) {
    symbol = 1;
  } else {
    // abs(value) >= 2
    auto* const acCtxs = ctx.acCtx.data() + (component << sizeLog2);
    auto* const expGolombCtxs =
      ctx.expGolombCtx.data() + component * numGolombCtx;

    symbol = 2
      + decodeACExpGolomb(
               ctx.expGolombOrder, acCtxs, sizeLog2, expGolombCtxs,
               numGolombCtx, dec);
  }
  value = sign ? -symbol : symbol;
}
}  // namespace pmc
