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

#ifdef __has_include
#  if __has_include(<version>)
#    include <version>
#  endif
#endif

#if __cpp_lib_bitops || __cpp_lib_int_pow2
#  include <bit>
#endif
#include <cstdint>
#include <limits>
#include <type_traits>

#include <lib/private/xtd/has_builtin.hpp>

namespace xtd {

//===========================================================================
// The number of set bits in argument

namespace simple {
  template<typename T>
  inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
  popcount(T x) noexcept
  {
    int n = 0;
    for (; x; x &= x - 1)
      n++;
    return n;
  }
}  // namespace simple

//---------------------------------------------------------------------------
// Origin: Hacker's delight, p. 71

namespace hak {
  inline constexpr int popcount(uint8_t x) noexcept
  {
    uint32_t y = x;
    y = (y * 0x08040201) >> 3;
    y &= 0x11111111;
    y *= 0x11111111;
    return y >> 28;
  }
}  // namespace hak

//---------------------------------------------------------------------------
// Origin: Hacker's delight, pp. 68--69

namespace hak {
  inline constexpr int popcount(uint32_t x) noexcept
  {
    uint32_t m = x;
    // Count nibbles
    for (int i = 0; i < 3; i++) {
      m = (m >> 1) & 0x77777777;
      x -= m;
    }
    // Count bytes and sum
    x = (x + (x >> 4)) & 0x0F0F0F0F;
    x *= 0x01010101;
    return x >> 24;
  }
}  // namespace hak

//---------------------------------------------------------------------------
// Origin: Hacker's delight, pp. 68--69

namespace hak {
  inline constexpr int popcount(uint64_t x) noexcept
  {
    uint64_t m = x;
    for (int i = 0; i < 3; i++) {
      m = (m >> 1) & 0x7777777777777777ull;
      x -= m;
    }
    x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0Full;
    x *= 0x0101010101010101ull;
    return x >> 56;
  }
}  // namespace hak

//---------------------------------------------------------------------------

namespace hak {
  template<typename T>
  inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
  popcount(T x) noexcept
  {
    if constexpr (sizeof(T) == 1)
      return popcount(uint8_t(x));
    else if constexpr (sizeof(T) <= 4)
      return popcount(uint32_t(x));
    else if constexpr (sizeof(T) <= 8)
      return popcount(uint64_t(x));
    static_assert(sizeof(T) <= 8);
  }
}  // namespace hak

//---------------------------------------------------------------------------

#if __cpp_lib_bitops
using std::popcount;
#else
template<typename T>
inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
popcount(T x) noexcept
{
  if constexpr (false)
    (void)0;
#  if __has_builtin(__builtin_popcount)
  else if constexpr (sizeof(T) <= sizeof(unsigned))
    return __builtin_popcount(x);
#  endif
#  if __has_builtin(__builtin_popcountll)
  else if constexpr (sizeof(T) <= sizeof(unsigned long long))
    return __builtin_popcountll(x);
#  endif
  else
    return hak::popcount<T>(x);
}
#endif  // _cpp_lib_bitops

//===========================================================================

namespace simple {
  template<typename T>
  inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
  countl_zero(T x) noexcept
  {
    for (int i = 1; i < 8 * sizeof(T); i <<= 1)
      x |= x >> i;
    return xtd::popcount(~x);
  }
}  // namespace simple

//===========================================================================

#if _cpp_lib_bitops
using std::countl_zero;
#else
template<typename T>
inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
countl_zero(T x) noexcept
{
  if constexpr (false)
    (void)0;
#  if __has_builtin(__builtin_clz)
  else if constexpr (sizeof(T) <= sizeof(unsigned))
    return x ? __builtin_clz(x) : 8 * sizeof(T);
#  endif
#  if __has_builtin(__builtin_clzll)
  else if constexpr (sizeof(T) <= sizeof(unsigned long long))
    return x ? __builtin_clzll(x) : 8 * sizeof(T);
#  endif
  else
    return simple::countl_zero(x);
}
#endif  // _cpp_lib_bitops

//===========================================================================

namespace simple {
  template<typename T>
  inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
  countr_zero(T x) noexcept
  {
    return xtd::popcount(~x & (x - 1));
  }
}  // namespace simple

//===========================================================================

#if _cpp_lib_bitops
using std::countr_zero;
#else
template<typename T>
inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
countr_zero(T x) noexcept
{
  if constexpr (false)
    (void)0;
#  if __has_builtin(__builtin_ffs)
  else if constexpr (sizeof(T) <= sizeof(unsigned))
    return x ? __builtin_ffs(x) - 1 : 8 * sizeof(T);
#  endif
#  if __has_builtin(__builtin_ffsll)
  else if constexpr (sizeof(T) <= sizeof(unsigned long long))
    return x ? __builtin_ffsll(x) - 1 : 8 * sizeof(T);
#  endif
  else
    return simple::countr_zero(x);
}
#endif  // _cpp_lib_bitops

//===========================================================================

namespace simple {
  template<typename T>
  inline constexpr std::enable_if_t<std::is_unsigned_v<T>, int>
  bit_width(T x) noexcept
  {
    return std::numeric_limits<T>::digits - xtd::countl_zero(x);
  }
}  // namespace simple

//---------------------------------------------------------------------------

#if __cpp_lib_int_pow2
using std::bit_width;
#else
using simple::bit_width;
#endif

//===========================================================================
// Number of bits to represent x in two's complement, including sign bit.

template<typename T>
inline constexpr std::enable_if_t<std::is_integral_v<T>, int>
signed_bit_width(T x) noexcept
{
  using U = std::make_unsigned_t<T>;
  if (x)
    return 1 + bit_width(x >= 0 ? U(x) : ~U(x));
  return 0;
}

//===========================================================================

}  // namespace xtd
