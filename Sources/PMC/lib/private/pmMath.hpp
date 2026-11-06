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

#include <lib/private/xtd/bit.hpp>

#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <tuple>
#include <type_traits>

namespace pmc {

// Class representing a fixed-length vector.
template<typename T, int32_t len> class Vec {
  static_assert(len > 0, "vector length lower or equal to 0");

public:
  using value_type = T;
  static constexpr size_t extent = len;

  // Constructs a vector of indeterminate values.
  constexpr Vec() = default;

  // Constructs a vector with all entries set to `v0`.
  constexpr Vec(const T& v0)
  {
    for (auto& v : _data) {
      v = v0;
    }
  }

  // Constructs a vector with the first entry set to `v0` and all other entries
  // set to `v1`. The length of the vector must be at least two.
  constexpr Vec(const T& v0, const T& v1)
  {
    static_assert(len > 1, "vector length lower or equal to 1");
    _data[0] = v0;
    for (int32_t i = 1; i < len; ++i) {
      _data[i] = v1;
    }
  }

  // Constructs a vector with the first entry set to `v0`, the second entry set
  // to `v1`, and all other entries set to `v2`. The length of the vector must
  // be at least three.
  constexpr Vec(const T& v0, const T& v1, const T& v2)
  {
    static_assert(len > 2, "vector length lower or equal to 2");
    _data[0] = v0;
    _data[1] = v1;
    for (int32_t i = 2; i < len; ++i) {
      _data[i] = v2;
    }
  }

  // Constructs a vector with the entries set to `v`.
  constexpr Vec(const T (&v)[len])
  {
    for (int32_t i = 0; i < len; ++i) {
      _data[i] = v[i];
    }
  }

  // Converts this vector to a vector of the same length with elements of type
  // `U`, with type checking performed at compile time. Invoke as Vec<U,N>(...)
  // or, static_cast<Vec<double,N>>(...).
  template<typename U>
  explicit constexpr
  operator Vec<U,len>() const {
    return vec_cast_impl<U>(*this, std::make_index_sequence<len>());
  }

  constexpr Vec(const Vec& vec) { _data = vec._data; }

  Vec& operator=(const Vec& rhs)
  {
    _data = rhs._data;
    return *this;
  }

  ~Vec(void) = default;

  // Vector element accessors.
  constexpr T& at(int32_t i)
  {
    assert(i >= 0 && i < len);
    return _data[i];
  }

  constexpr T at(int32_t i) const
  {
    assert(i >= 0 && i < len);
    return _data[i];
  }

  constexpr T& operator[](int32_t i)
  {
    assert(i >= 0 && i < len);
    return _data[i];
  }

  constexpr T operator[](int32_t i) const
  {
    assert(i >= 0 && i < len);
    return _data[i];
  }

  // Vector data accessors.
  constexpr T* data() { return _data.data(); }

  constexpr const T* data() const { return _data.data(); }

  // Returns the length of the vector.
  constexpr int32_t size() const { return len; }

  // Begin and end accessors.
  T* begin() { return _data.data(); }
  const T* begin() const { return _data.data(); }
  const T* cbegin() const { return _data.data(); }

  T* end() { return _data.data() + _data.size(); }
  const T* end() const { return _data.data() + _data.size(); }
  const T* cend() const { return _data.data() + _data.size(); }

private:
  template<typename U, size_t... Idxs>
  static constexpr Vec<U,len> vec_cast_impl(
    const Vec<T,len>& src, std::index_sequence<Idxs...>)
  {
    return Vec<U,len>{static_cast<U>(src[Idxs])...};
  }

private:
  std::array<T, len> _data;
};

// Writes vector entries to an output stream.
template<typename T, int32_t len>
std::ostream&
operator<<(std::ostream& stream, const Vec<T, len>& vec)
{
  for (int32_t i = 0; i < len; ++i) {
    stream << vec[i];
    if (i + 1 < len) {
      stream << ' ';
    }
  }
  return stream;
}

// Reads vector entries from an input stream.
template<typename T, int32_t len>
std::istream&
operator>>(std::istream& stream, Vec<T, len>& vec)
{
  for (int32_t i = 0; i < len; ++i) {
    stream >> vec[i];
  }
  return stream;
}

// Returns true if all `lhs` vector entries are equal to `rhs` scalar. Otherwise
// returns false.
template<typename T, int32_t len>
constexpr bool
operator==(const Vec<T, len>& lhs, const T& rhs)
{
  // This is to catch cases where AVec is used and the number of dimensions
  // might not equal the vector width.
  static_assert(len <= 3);
  for (int32_t i = 0; i < len; ++i) {
    if (lhs[i] != rhs) {
      return false;
    }
  }
  return true;
}

// Returns true if all `rhs` vector entries are equal to `lhs` scalar. Otherwise
// returns false.
template<typename T, int32_t len>
constexpr bool
operator==(const T& lhs, const Vec<T, len>& rhs)
{
  // This is to catch cases where AVec is used and the number of dimensions
  // might not equal the vector width.
  static_assert(len <= 3);
  for (int32_t i = 0; i < len; ++i) {
    if (lhs != rhs[i]) {
      return false;
    }
  }
  return true;
}

// Returns true if all `lhs` vector entries are equal to the corresponding `rhs`
// vector entries. Otherwise returns false.
template<typename T, int32_t len>
constexpr bool
operator==(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  // This is to catch cases where AVec is used and the number of dimensions
  // might not equal the vector width.
  static_assert(len <= 3);
  for (int32_t i = 0; i < len; ++i) {
    if (lhs[i] != rhs[i]) {
      return false;
    }
  }
  return true;
}

// Returns true if the first `dim` elements of `a` are equal to the
// corresponding `b` elements; otherwise returns false.
template<typename T, int32_t N>
static bool
equalUpToDim(const int dim, const Vec<T,N>& a, const Vec<T,N>& b)
{
  for (int32_t i = 0; i < dim; ++i)
    if (a[i] != b[i])
      return false;
  return true;
}

// Finds the first pair of corresponding entries in vectors `lhs` and `rhs` that
// are not equal, and returns true if `lhs` entry is less than `rhs` entry.
// Otherwise returns false. For example,
//
//   lhs        :  [1 2 3]  [1 2 3]  [1 2 3]
//   rhs        :  [1 2 3]  [1 3 2]  [1 1 4]
//   lhs < rhs  :  false    false    true
//
template<typename T, int32_t len>
bool
operator<(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    if (lhs[i] != rhs[i]) {
      return lhs[i] < rhs[i];
    }
  }
  return false;
}

// Finds the first pair of corresponding entries in vectors `lhs` and `rhs` that
// are not equal, and returns true if `lhs` entry is less than or equal to `rhs`
// entry. Otherwise returns false. For example,
//
//   lhs         :  [1 2 3]  [1 2 3]  [1 2 3]
//   rhs         :  [1 2 3]  [1 3 2]  [1 1 4]
//   lhs <= rhs  :  true     false    true
//
template<typename T, int32_t len>
bool
operator<=(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    if (lhs[i] != rhs[i]) {
      return lhs[i] < rhs[i];
    }
  }
  return true;
}

// Finds the first pair of corresponding entries in vectors `lhs` and `rhs` that
// are not equal, and returns true if `lhs` entry is greater than `rhs` entry.
// Otherwise returns false. For example,
//
//   lhs        :  [1 2 3]  [1 2 3]  [1 2 3]
//   rhs        :  [1 2 3]  [1 3 2]  [1 1 4]
//   lhs > rhs  :  false     true    false
//
template<typename T, int32_t len>
bool
operator>(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  return !(lhs <= rhs);
}

// Finds the first pair of corresponding entries in vectors `lhs` and `rhs` that
// are not equal, and returns true if `lhs` entry is greater than or equal to
// `rhs` entry. Otherwise returns false. For example,
//
//   lhs         :  [1 2 3]  [1 2 3]  [1 2 3]
//   rhs         :  [1 2 3]  [1 3 2]  [1 1 4]
//   lhs >= rhs  :  true     true     false
//
template<typename T, int32_t len>
bool
operator>=(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  return !(lhs < rhs);
}

// Returns true if there exists at least one `lhs` vector entry not equal to the
// corresponding `rhs` vector entry. Otherwise returns false.
template<typename T, int32_t len>
constexpr bool
operator!=(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    if (lhs[i] != rhs[i]) {
      return true;
    }
  }
  return false;
}

// Returns a negative copy of the `rhs` vector.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator-(const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = -rhs[i];
  }
  return res;
}

// Returns the sum of `lhs` and `rhs` vectors.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator+(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] + rhs[i];
  }
  return res;
}

// Returns the difference of `lhs` and `rhs` vectors.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator-(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] - rhs[i];
  }
  return res;
}

// Returns component-wise product of `lhs` and `rhs` vectors.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator*(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] * rhs[i];
  }
  return res;
}

// Returns component-wise division of `lhs` and `rhs` vectors.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator/(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] / rhs[i];
  }
  return res;
}

// Adds `rhs` vector to `lhs` vector and returns a reference to the resulting
// `lhs` vector.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator+=(Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] += rhs[i];
  }
  return lhs;
}

// Subtracts `rhs` vector from `lhs` vector and returns a reference to the
// resulting `lhs` vector.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator-=(Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] -= rhs[i];
  }
  return lhs;
}

// Applies component-wise multiplication of `lhs` vector with `rhs` vector and
// returns a reference to the resulting `lhs` vector.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator*=(Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] *= rhs[i];
  }
  return lhs;
}

// Applies component-wise division of `lhs` vector by `rhs` vector and returns
// a reference to the resulting `lhs` vector.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator/=(Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] /= rhs[i];
  }
  return lhs;
}

// Returns a vector populated with the sum of scalar `lhs` and the entries of
// vector `rhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator+(const T lhs, const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs + rhs[i];
  }
  return res;
}

// Returns a vector populated with the entries of vector `rhs` subtracted from
// scalar `lhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator-(const T lhs, const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs - rhs[i];
  }
  return res;
}

// Returns the product of scalar `lhs` and vector `rhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator*(const T lhs, const Vec<T, len>& rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs * rhs[i];
  }
  return res;
}

// Returns a vector populated with the negatives of scalar `rhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator-(const T rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = -rhs;
  }
  return res;
}

// Returns a vector populated with the sum of the entries of vector `lhs` and
// scalar `rhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator+(const Vec<T, len>& lhs, const T rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] + rhs;
  }
  return res;
}

// Returns a vector populated with the scalar `rhs` subtracted from the entries
// of vector `lhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator-(const Vec<T, len>& lhs, const T rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] - rhs;
  }
  return res;
}

// Returns the product of vector `lhs` and scalar `rhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator*(const Vec<T, len>& lhs, const T rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] * rhs;
  }
  return res;
}

// Returns a vector populated with the entries of vector `lhs` divided by scalar
// `rhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>
operator/(const Vec<T, len>& lhs, const T rhs)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = lhs[i] / rhs;
  }
  return res;
}

// Adds scalar `rhs` to vector `lhs` and returns a reference to the resulting
// vector `lhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator+=(Vec<T, len>& lhs, const T rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] += rhs;
  }
  return lhs;
}

// Subtracts scalar `rhs` from vector `lhs` and returns a reference to the
// resulting vector `lhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator-=(Vec<T, len>& lhs, const T rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] -= rhs;
  }
  return lhs;
}

// Multiplies the entries of vector `lhs` by scalar `rhs` and returns a
// reference to the resulting vector `lhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator*=(Vec<T, len>& lhs, const T rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] *= rhs;
  }
  return lhs;
}

// Divides the entries of vector `lhs` by scalar `rhs` and returns a reference
// to the resulting vector `lhs`.
template<typename T, int32_t len>
constexpr Vec<T, len>&
operator/=(Vec<T, len>& lhs, const T rhs)
{
  for (int32_t i = 0; i < len; ++i) {
    lhs[i] /= rhs;
  }
  return lhs;
}

// Returns L1 norm of a vector, the sum of absolute values of all entries.
template<typename R, typename T, int32_t len>
constexpr R
norm1(const Vec<T, len>& vec)
{
  auto res = R(0);
  for (int32_t i = 0; i < len; ++i) {
    res += std::abs(vec[i]);
  }
  return res;
}

// Returns the square of the L2 norm of a vector, the sum of the squares of all
// entries.
template<typename R, typename T, int32_t len>
constexpr R
norm2(const Vec<T, len>& vec)
{
  auto res = R(0);
  for (int32_t i = 0; i < len; ++i) {
    const auto v {R(vec[i])};
    res += v * v;
  }
  return res;
}

// Returns L2 norm of a vector raised to the fourth power.
template<typename R, typename T, int32_t len>
constexpr R
norm2sq(const Vec<T, len>& vec)
{
  auto res = norm2<R>(vec);
  return res * res;
}

// Returns the infinity norm of a vector, the maximum absolute value of all
// entries.
template<typename R, typename T, int32_t len>
constexpr R
normInf(const Vec<T, len>& vec)
{
  auto res = R(0);
  for (int32_t i = 0; i < len; ++i) {
    res = std::max(res, R(std::abs(vec[i])));
  }
  return res;
}

// Returns a normalized copy of vector `vec`, with the Euclidean length of one,
// unless `vec` is zero.
template<typename T, int32_t len>
[[nodiscard]] Vec<T, len>
normalize(Vec<T, len> vec)
{
  const T n2 = norm2<T>(vec);
  if (n2 != T(0)) {
    T invNorm = static_cast<T>(1) / std::sqrt(n2);
    vec *= invNorm;
  }
  return vec;
}

// Returns a copy of vector `vec` with all entries rounded to the nearest
// value.
template<typename T, int32_t len>
[[nodiscard]] Vec<T, len>
round(Vec<T, len> vec)
{
  for (int32_t i = 0; i < len; ++i) {
    vec[i] = std::round(vec[i]);
  }
  return vec;
}

// Restricts the value `v` to be within the interval `[lo, hi]`.
template<class T>
[[nodiscard]] T
clamp(const T& v, const T& lo, const T& hi)
{
  assert(!(hi < lo));
  return (v < lo) ? lo : (hi < v) ? hi : v;
}

// Restricts the elements of vector `vec` to be within the interval `[lo, hi]`.
template<typename T, int32_t len>
[[nodiscard]] Vec<T, len>
clamp(Vec<T, len> vec, const T& lo, const T& hi)
{
  for (int32_t i = 0; i < len; ++i) {
    vec[i] = clamp(vec[i], lo, hi);
  }
  return vec;
}

// Returns the minimum value among all vector entries.
template<typename T, int32_t len>
[[nodiscard]] T
min(const Vec<T, len>& vec)
{
  T minValue {vec[0]};
  for (int32_t i = 1; i < len; ++i) {
    minValue = std::min(minValue, vec[i]);
  }
  return minValue;
}

// Returns the maximum value among all vector entries.
template<typename T, int32_t len>
[[nodiscard]] T
max(const Vec<T, len>& vec)
{
  T maxValue {vec[0]};
  for (int32_t i = 1; i < len; ++i) {
    maxValue = std::max(maxValue, vec[i]);
  }
  return maxValue;
}

//=============================================================================

namespace detail {
inline constexpr int32_t kInvSqrtTableSizeLog2 = 7;
inline constexpr int32_t kInvSqrtTableHalfSize = 1 << (kInvSqrtTableSizeLog2 - 1);
inline constexpr int32_t kInvSqrtTablePrecision = 15;

// Initial estimates E_k
//   \left\lfloor
//      2^{B_Y} \cdot \sqrt{\frac{2^{B_T}}{k}} + \frac{1}{2}
//   \right\rfloor
inline constexpr uint16_t kInvSqrtEst0[] = {
  46341, 45983, 45633, 45292, 44957, 44630, 44310, 43997, 43691, 43390, 43096,
  42808, 42525, 42248, 41977, 41710, 41449, 41192, 40940, 40693, 40450, 40211,
  39977, 39746, 39520, 39297, 39078, 38863, 38651, 38443, 38238, 38036, 37837,
  37642, 37449, 37260, 37073, 36889, 36708, 36529, 36353, 36179, 36008, 35840,
  35673, 35509, 35347, 35188, 35030, 34875, 34722, 34571, 34421, 34274, 34128,
  33985, 33843, 33703, 33564, 33427, 33292, 33159, 33027, 32897, 32768, 32641,
  32515, 32391, 32268, 32146, 32026, 31907, 31790, 31673, 31558, 31445, 31332,
  31221, 31111, 31002, 30894, 30787, 30682, 30577, 30474, 30371, 30270, 30169,
  30070, 29972, 29874, 29778, 29682, 29587, 29494, 29401, 29309, 29217, 29127,
  29038, 28949, 28861, 28774, 28688, 28602, 28518, 28434, 28350, 28268, 28186,
  28105, 28024, 27945, 27866, 27787, 27709, 27632, 27556, 27480, 27405, 27330,
  27256, 27183, 27110, 27038, 26966, 26895, 26825, 26755, 26686, 26617, 26548,
  26481, 26413, 26346, 26280, 26214, 26149, 26084, 26020, 25956, 25893, 25830,
  25767, 25705, 25644, 25583, 25522, 25462, 25402, 25342, 25283, 25225, 25167,
  25109, 25051, 24994, 24938, 24882, 24826, 24770, 24715, 24660, 24606, 24552,
  24498, 24445, 24392, 24339, 24287, 24235, 24184, 24132, 24081, 24031, 23980,
  23930, 23881, 23831, 23782, 23733, 23685, 23637, 23589, 23541, 23494, 23447,
  23400, 23354, 23307, 23262, 23216, 23170,
};

static_assert(
  std::extent_v<decltype(kInvSqrtEst0)> == 3 * kInvSqrtTableHalfSize + 1);

static_assert(
  kInvSqrtEst0[kInvSqrtTableHalfSize] == 1 << kInvSqrtTablePrecision);
}

//-----------------------------------------------------------------------------

// Returns an integer closest to `2^30 / sqrt(x)`.
inline uint64_t
approximateISqrt(uint64_t x)
{
  using namespace detail;

  // round(x / 2^s)
  auto divExp2 = [](uint64_t x, int s) { return (x + (1ull << s >> 1)) >> s; };

  assert(x > 0);
  constexpr int kSbits = 31;
  constexpr int32_t kYbits = 15;
  constexpr int32_t kDbits = 15;
  constexpr int32_t kFbits = 10;
  constexpr int32_t kFinalBits = 30;
  constexpr uint64_t kOne = 1ull << (kYbits + kDbits);
  constexpr uint64_t kHalf = kOne >> 1;

  // s: Normalize x to 4000_0000..ffff_ffff
  const int32_t halfXbits = xtd::bit_width(x) >> 1;
  const int32_t xShift = kSbits - 2 * halfXbits;
  const uint64_t s = xShift >= 0 ? x << xShift : x >> -xShift;

  // initial normalized estimate of 1/sqrt(y).
  // Range is 23170..46341
  constexpr int32_t m = kSbits - kInvSqrtTableSizeLog2;
  const int32_t idx = int32_t((s >> m) - kInvSqrtTableHalfSize);
  const uint64_t y0 =
    (kInvSqrtEst0[idx] << (kYbits - kInvSqrtTablePrecision))
    - divExp2((kInvSqrtEst0[idx] - kInvSqrtEst0[idx + 1])
           * ((s & ((1 << m) - 1)) >> (m - kFbits)),
         kInvSqrtTablePrecision + kFbits - kYbits);

  // Newton iteration: y_{n+1} = y_n * ( 1.5 - 0.5 * S * y_n^2 )
  // Range is 1fffaa04..80001219
  const uint64_t y0sqr = divExp2(y0 * y0, kYbits - kDbits);

  // Range is 1fffaa04..20000486
  const uint64_t s_y0sqr = divExp2(y0sqr * s, kSbits + 1);

  const uint64_t y = ((kOne + kHalf) - s_y0sqr) * y0;

  return divExp2(y, halfXbits + 2 * kYbits + kDbits - kFinalBits);
}

//=============================================================================

// Returns an integer approximating the square root of `x`.
inline uint64_t
approximateSqrt(uint64_t x)
{
  if (x < 2) {
    return x;
  }
  return (x * approximateISqrt(x) + (1 << 29)) >> 30;
}

// Returns the result of dividing `scalar` by `2^shift` and rounding the
// quotient away from zero.
template<typename T>
constexpr T
divExp2RoundHalfInf(T scalar, int32_t shift)
{
  assert(shift > 0);
  const auto s0 = T(1) << (shift - 1);
  return scalar >= 0 ? (s0 + scalar) >> shift : -((s0 - scalar) >> shift);
}

// Returns a vector populated with the result of dividing `vec` entries by
// `2^shift` and rounding the quotients away from zero.
template<typename T, int32_t len>
constexpr Vec<T, len>
divExp2RoundHalfInf(const Vec<T, len>& vec, int32_t shift)
{
  Vec<T, len> res;
  for (int32_t i = 0; i < len; ++i) {
    res[i] = divExp2RoundHalfInf(vec[i], shift);
  }
  return res;
}

// Returns the dot product of two vectors.
template<typename R, typename T, int32_t len>
constexpr R
dot(const Vec<T, len>& lhs, const Vec<T, len>& rhs)
{
  auto res = R(0);
  for (int32_t i = 0; i < len; ++i) {
    const auto v1 {R(lhs[i])};
    const auto v2 {R(rhs[i])};
    res += v1 * v2;
  }
  return res;
}

// Computes the hash of vector entries.
template<typename T, int32_t len> struct HashVec {
  std::size_t operator()(Vec<T, len> const& vec) const
  {
    auto seed = std::hash<T>()(vec[0]);
    for (int32_t i = 1; i < len; ++i) {
      seed ^= std::hash<T>()(vec[i]) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
    return seed;
  }
};

template<class T> using Vec3 = Vec<T, 3>;
template<class T> using Vec4 = Vec<T, 4>;

template<class T> using HashVec3 = HashVec<T, 3>;

// Returns the cross product of two vectors.
template<typename R, typename T>
constexpr Vec3<R>
cross(const Vec3<T>& lhs, const Vec3<T>& rhs)
{
  const R a1(lhs[0]);
  const R b1(lhs[1]);
  const R c1(lhs[2]);
  const R a2(rhs[0]);
  const R b2(rhs[1]);
  const R c2(rhs[2]);
  Vec3<R> res;
  res[0] = b1 * c2 - c1 * b2;
  res[1] = c1 * a2 - a1 * c2;
  res[2] = a1 * b2 - b1 * a2;
  return res;
}

// Returns a copy of vector `v` with its entries ordered in the ascending order.
template<class T>
Vec3<T>
orderComponents(Vec3<T> v)
{
  if (v[0] > v[1])
    std::swap(v[0], v[1]);
  if (v[1] > v[2])
    std::swap(v[1], v[2]);
  if (v[0] > v[1])
    std::swap(v[0], v[1]);
  return v;
}

// returns barycentric coordinates (u, v, w) for
// point p with respect to triangle (a, b, c)
template<typename R, typename T>
Vec3<R> barycentricCoordinates(
    const Vec3<T> &p,
    const Vec3<T> &a,
    const Vec3<T> &b,
    const Vec3<T> &c) {
  const Vec3<R> v0{b - a};
  const Vec3<R> v1{c - a};
  const Vec3<R> v2{p - a};
  const auto d00 = dot<R>(v0, v0);
  const auto d01 = dot<R>(v0, v1);
  const auto d11 = dot<R>(v1, v1);
  const auto d20 = dot<R>(v2, v0);
  const auto d21 = dot<R>(v2, v1);
  const auto denom = d00 * d11 - d01 * d01;
  const auto v = (d11 * d20 - d01 * d21) / denom;
  const auto w = (d00 * d21 - d01 * d20) / denom;
  const auto u = R(1) - v - w;
  return Vec3<R>(u, v, w);
}

// Returns six times the sample variance of three values.
inline int64_t varianceTimesSix(int64_t a, int64_t b , int64_t c) {
  // The sum of squared deviations from the mean (a-m)^2 + (b-m)^2 + (c-m)^2 is
  // computed as [(a-b)^2 + (a-c)^2 + (b-c)^2] / 3, which needs no mean.
  const int64_t ab = a - b;
  const int64_t ac = a - c;
  const int64_t bc = b - c;
  const int64_t abSq = ab * ab;
  const int64_t acSq = ac * ac;
  const int64_t bcSq = bc * bc;
  const int64_t varianceTimesSix = abSq + acSq + bcSq;
  return varianceTimesSix;
}

using Triangle = Vec<int32_t, 3>;

using HashTriangle = HashVec3<int32_t>;

template<class T> using Vec2 = Vec<T, 2>;

// Represents an axis-aligned box containing a set of points. The main purpose
// of this class is to be used as a bounding box. It provides methoods for this
// use case.
template<typename T, int32_t len> struct Box {
  Box() = default;

  Box(T minValue, T maxValue) : min(minValue), max(maxValue) {}

  Box(const Vec<T, len>& minVec, const Vec<T, len>& maxVec)
    : min(minVec), max(maxVec)
  {}

  // Calculates the bounding box for a set of points given by `begin` and `end`
  // iterators. The `end` point is not included.
  template<typename ForwardIt>
  Box(ForwardIt begin, ForwardIt end)
    : Box(std::numeric_limits<T>::max(), std::numeric_limits<T>::lowest())
  {
    for (auto it = begin; it != end; ++it) {
      auto& pt = *it;
      for (int32_t k = 0; k < len; ++k) {
        max[k] = std::max(max[k], pt[k]);
        min[k] = std::min(min[k], pt[k]);
      }
    }
  }

  // Updates the bounding box to contain a new `point`.
  void insert(const Vec<T, len>& point)
  {
    for (int32_t k = 0; k < len; ++k) {
      min[k] = std::min(min[k], point[k]);
      max[k] = std::max(max[k], point[k]);
    }
  }

  // Indicates whether the bounding box contains a `point`.
  bool contains(const Vec<T, len>& point) const
  {
    for (int32_t k = 0; k < len; ++k) {
      if (point[k] < min[k] || point[k] > max[k]) {
        return false;
      }
    }
    return true;
  }

  // Returns the dimensionality of the bounding box space.
  int32_t size() const { return len; }

  // The bounding box boundary.
  Vec<T, len> min;
  Vec<T, len> max;
};

template<class T> using Box3 = Box<T, 3>;

template<class T> using Box2 = Box<T, 2>;

// Returns `2^x`.
constexpr int64_t
ipower2(uint32_t x)
{
  return int64_t(1) << x;
}

// Returns `2^x - 1`.
constexpr int64_t
ipower2minus1(uint32_t x)
{
  return ipower2(x) - 1;
}

// returns the median of (a, b, c)
template<typename T>
T median(const T &a, const T &b, const T &c)
{
  return std::max(std::min(a,b), std::min(std::max(a,b),c));
}

//=============================================================================

/** Approximate division operator using multiplication by reciprocal divisor */
struct ApproximateDivider {
  static constexpr int kDbits = 8;
  static constexpr int kRbits = 8;
  static constexpr int kSbits = 8;
  static constexpr int kLutSize = 1 << kDbits >> 1;

  // Fixed-point bits to represent unity
  static constexpr int kLgOne = kSbits + kDbits - 2;

  static constexpr std::array kRecip = [](){
    std::array<uint8_t, kLutSize> tab {};
    for (int i = 0; i < kLutSize; i++)
      tab[i] = (1 << kLgOne) / (i + kLutSize);
    return tab;
  }();

  // Approximates 2^kLgOne * num / denom
  constexpr auto operator()(int64_t num, uint64_t denom) const noexcept {
    const auto bw = xtd::bit_width(denom);
    const auto rdenom = denom << kDbits >> bw;
    const auto idenom = kRecip[rdenom & (kLutSize - 1)];
    return bw > kRbits
      ? divExp2RoundHalfInf(num * idenom, bw - kRbits)
      : (num * idenom) << kRbits >> bw;
  }
};

//=============================================================================

template<typename T>
inline bool inRange(T val, T min, T max)
{
  return val >= min && val <= max;
}

//=============================================================================

}  // namespace pmc

// Provides std::tuple_size interface for pmc::Vec.
template <class T, int32_t N>
struct std::tuple_size<pmc::Vec<T, N>>
  : public std::integral_constant<size_t, size_t(N)>
{};

// Provides std::tuple_element interface for pmc::Vec.
template <size_t I, class T, int32_t N>
struct std::tuple_element<I, pmc::Vec<T, N>>
{
  static_assert(I < size_t(N), "Index out of bounds in std::tuple_element<>");
  using type = T;
};
