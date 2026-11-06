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

#include <bit>
#include <bitset>
#include <cassert>
#include <cstdint>
#include <iterator>
#include <type_traits>
#include <utility>
#include <string>

namespace pmc {

//===========================================================================
// An iterator that returns 0 when accessing past the end.  Used to simplify
// parsing: if at the end of parsing the iterator is at the end, an overflow
// has occurred.
// todo: relocate

template<typename It> struct PaddedStreamIterator {
  using iterator = PaddedStreamIterator;
  using traits = std::iterator_traits<It>;
  using iterator_category = typename traits::iterator_category;
  using value_type = typename traits::value_type;
  using difference_type = typename traits::difference_type;
  using pointer = typename traits::pointer;
  using reference = typename traits::reference;

  PaddedStreamIterator(It begin, It end) : _it(begin), _end(end) {}

  value_type operator*() const { return _it < _end ? *_it : value_type {}; }

  iterator& operator++()
  {
    ++_it;
    return *this;
  }

  iterator operator++(int)
  {
    auto cur = *this;
    ++*this;
    return cur;
  }

  // todo: this assumes contiguous iterator
  bool good() const { return _it <= _end; }

  // todo: this assumes contiguous iterator
  bool canRead(int n) const { return n <= std::distance(_it, _end); }

  //private:
  It _it, _end;
};

template<typename It> struct BoundedOutputIterator {
  using iterator = BoundedOutputIterator;
  using traits = std::iterator_traits<It>;
  using iterator_category = std::output_iterator_tag;
  using value_type = typename traits::value_type;
  using difference_type = typename traits::difference_type;
  using pointer = typename traits::pointer;
  using reference = typename traits::reference;

  BoundedOutputIterator(It begin, It end) : _it(begin), _end(end) {}

  iterator& operator*() { return *this; }

  value_type operator=(value_type val) const
  {
    if (_it < _end)
      *_it = val;
    return val;
  }

  iterator& operator++()
  {
    ++_it;
    return *this;
  }

  iterator operator++(int)
  {
    auto cur = *this;
    ++*this;
    return cur;
  }

  // todo: this assumes contiguous iterator
  bool good() const { return _it <= _end; }

  //private:
  It _it, _end;
};

//===========================================================================
// todo: relocate

/** Writes bits to a bytestream in network order */
template<class OutputIt> class ByteStreamWriter : public OutputIt {
public:
  template<typename... Args>
  explicit ByteStreamWriter(Args&&... args)
    : OutputIt(std::forward<Args>(args)...)
  {}

  /** Writes a single bit to the stream */
  ByteStreamWriter& operator=(bool b);

  /** No-op to emulate LegacyOutputIterator */
  ByteStreamWriter& operator*() noexcept { return *this; };

  /** No-op to emulate LegacyOutputIterator */
  ByteStreamWriter& operator++() noexcept { return *this; };

  /** No-op to emulate LegacyOutputIterator */
  ByteStreamWriter& operator++(int) noexcept { return *this; };

  /** Pads with zeros then flushes any partially constructed byte */
  ByteStreamWriter& byte_align();

private:
  // Bit accumulator.  Contains a sentinel bit to detect when it is full.
  uint16_t _accum {1};
};

//---------------------------------------------------------------------------

template<class OutputIt>
ByteStreamWriter<OutputIt>&
ByteStreamWriter<OutputIt>::operator=(bool b)
{
  _accum = (_accum << 1) | uint16_t(b);

  if (_accum > 0xff) {
    *(*(OutputIt*)this)++ = _accum;
    _accum = 1;
  }

  return *this;
}

//---------------------------------------------------------------------------

template<class OutputIt>
ByteStreamWriter<OutputIt>&
ByteStreamWriter<OutputIt>::byte_align()
{
  // NB: Nothing to do if no partial byte is present
  while (_accum != 1)
    operator=(false);
  return *this;
}

//===========================================================================
// todo: relocate

template<class T> struct remove_cvref {
  typedef std::remove_cv_t<std::remove_reference_t<T>> type;
};

/** Reads bits from a bytestream in network order */
template<class InputIt> class ByteStreamReader : public InputIt {
public:
  template<typename... Args>
  explicit ByteStreamReader(Args&&... args)
    : InputIt(std::forward<Args>(args)...)
  {}

  /** Reads a single, current bit from the stream */
  bool operator*() const;

  /** Advances to the next bit in the stream */
  ByteStreamReader& operator++() noexcept;

  /** Advances to the next bit in the stream */
  ByteStreamReader operator++(int) noexcept;

  /** Discards any partially consumed byte */
  ByteStreamReader& byte_align();

  bool canRead(size_t nbits) const noexcept;

private:
  // Current bit index
  uint8_t _bitIdx {7};
};

//---------------------------------------------------------------------------

template<class InputIt>
bool
ByteStreamReader<InputIt>::operator*() const
{
  return (InputIt::operator*() >> _bitIdx) & 1;
}

//---------------------------------------------------------------------------

template<class InputIt>
ByteStreamReader<InputIt>&
ByteStreamReader<InputIt>::operator++() noexcept
{
  if (!_bitIdx--) {
    _bitIdx = 7;
    InputIt::operator++();
  }

  return *this;
}

//---------------------------------------------------------------------------

template<class InputIt>
ByteStreamReader<InputIt>
ByteStreamReader<InputIt>::operator++(int) noexcept
{
  ByteStreamReader<InputIt> curIt = *this;
  ++*this;
  return curIt;
}

//---------------------------------------------------------------------------

template<class InputIt>
ByteStreamReader<InputIt>&
ByteStreamReader<InputIt>::byte_align()
{
  if (_bitIdx != 7) {
    _bitIdx = 0;
    ++*this;
  }

  return *this;
}

//---------------------------------------------------------------------------

template<class InputIt>
bool
ByteStreamReader<InputIt>::canRead(size_t nbits) const noexcept
{
  return InputIt::canRead(nbits >> 3);
}

//===========================================================================

template<class OutputIt> class BitSerializer : public OutputIt {
public:
  template<typename... Args>
  explicit BitSerializer(Args&&... args)
    : OutputIt(std::forward<Args>(args)...)
  {}

  void b(bool);
  template<size_t N> void b(std::bitset<N> bs);

  void un(uint8_t, uint64_t);
  void sn(uint8_t, int64_t);
  void ue(uint64_t);
  void se(int64_t);
  void uek(uint8_t, uint64_t);

  // unsigned, generalized unary (start,step,stop) code (7,7,∞)
  void uss7(uint64_t);

  // pascal (length-prefixed) string
  void str(std::string_view);

  // non-empty pascal (length-prefixed) string
  void strnz(std::string_view);

  template<typename T> void b(T);
  template<typename T> void un(uint8_t, T);
  template<typename T> void sn(uint8_t, T);
  template<typename T> void ue(T);
  template<typename T> void se(T);
  template<typename T> void uek(uint8_t, T);
  template<typename T> void uss7(T);

private:
  void writeBit(bool b);
};

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::writeBit(bool b)
{
  *(*this)++ = b;
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::b(bool b)
{
  writeBit(b);
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<size_t N>
void
BitSerializer<OutputIt>::b(std::bitset<N> bs)
{
  for (size_t i = 0; i < N; i++)
    writeBit(bs[i]);
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::un(uint8_t n, uint64_t val)
{
  for (int i = int(n) - 1; i >= 0; i--)
    *(*this)++ = (val >> i) & 1;
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::sn(uint8_t n, int64_t val)
{
  un(n, uint64_t(val));
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::ue(uint64_t val)
{
  uint8_t k = 0;

  while (val >= (uint64_t(1) << k)) {
    b(0);
    val -= uint64_t(1) << k++;
  }

  b(1);
  while (k--)
    b((val >> k) & 1);
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::se(int64_t val)
{
  bool sign = val > 0;
  ue((uint64_t(std::abs(val)) << 1) - sign);
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::uek(uint8_t k, uint64_t val)
{
  while (val >= (uint64_t(1) << k)) {
    b(0);
    val -= uint64_t(1) << k++;
  }

  b(1);
  while (k--)
    b((val >> k) & 1);
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::uss7(uint64_t val)
{
  int k = 7;
  for (; val >= (uint64_t(1) << k); k += 7)
    val -= uint64_t(1) << k;

  while (k) {
    b(k > 7);
    for (int i = 0; i < 7; i++)
      b((val >> --k) & 1);
  }
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::str(std::string_view val)
{
  OutputIt::byte_align();
  uss7(val.size());

  for (auto c : val)
    un(8, c);
}

//----------------------------------------------------------------------------

template<class OutputIt>
void
BitSerializer<OutputIt>::strnz(std::string_view val)
{
  OutputIt::byte_align();
  uss7(val.size() - 1);
  assert(!val.empty());

  for (auto c : val)
    un(8, c);
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<typename T>
void
BitSerializer<OutputIt>::b(T val)
{
  b(static_cast<bool>(val));
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<typename T>
void
BitSerializer<OutputIt>::un(uint8_t n, T val)
{
  // todo: if constexpr (std::is_signed_v<T>), remove sign bit
  un(n, static_cast<uint64_t>(val));
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<typename T>
void
BitSerializer<OutputIt>::sn(uint8_t n, T val)
{
  sn(n, static_cast<int64_t>(val));
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<typename T>
void
BitSerializer<OutputIt>::ue(T val)
{
  ue(static_cast<uint64_t>(val));
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<typename T>
void
BitSerializer<OutputIt>::se(T val)
{
  se(static_cast<int64_t>(val));
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<typename T>
void
BitSerializer<OutputIt>::uek(uint8_t k, T val)
{
  uek(k, static_cast<uint64_t>(val));
}

//----------------------------------------------------------------------------

template<class OutputIt>
template<typename T>
void
BitSerializer<OutputIt>::uss7(T val)
{
  uss7(static_cast<uint64_t>(val));
}

//============================================================================

template<class InputIt> class BitDeserializer : public InputIt {
public:
  template<typename... Args>
  BitDeserializer(Args&&... args) : InputIt(std::forward<Args>(args)...)
  {}

  void b(bool&);
  template<size_t N> void b(std::bitset<N>&);

  void un(uint8_t, uint64_t&);
  void sn(uint8_t, int64_t&);
  void ue(uint64_t&);
  void se(int64_t&);
  void uek(uint8_t, uint64_t&);

  // unsigned, generalized unary (start,step,stop) code (7,7,∞)
  void uss7(uint64_t&);

  // pascal (length-prefixed) string
  void str(std::string&);

  // non-empty pascal (length-prefixed) string
  void strnz(std::string&);

  template<typename T> void b(T&);
  template<typename T> void un(uint8_t, T&);
  template<typename T> void sn(uint8_t, T&);
  template<typename T> void ue(T&);
  template<typename T> void se(T&);
  template<typename T> void uek(uint8_t, T&);
  template<typename T> void uss7(T&);

private:
  bool readBit();
  void strBytes(std::string&, size_t len);
};

//----------------------------------------------------------------------------

template<class InputIt>
bool
BitDeserializer<InputIt>::readBit()
{
  return bool(*(*this)++);
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::b(bool& b)
{
  b = readBit();
}

//----------------------------------------------------------------------------

template<class InputIt>
template<size_t N>
void
BitDeserializer<InputIt>::b(std::bitset<N>& bs)
{
  for (size_t i = 0; i < N; i++)
    bs[i] = readBit();
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::un(uint8_t n, uint64_t& val)
{
  uint64_t acc = 0;
  for (int i = int(n); i > 0; i--)
    acc = (acc << 1) | uint64_t(readBit());
  val = acc;
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::sn(uint8_t n, int64_t& val)
{
  uint64_t truncated = 0;
  un(n, truncated);

  int pad = 64 - n;
  val = int64_t(truncated << pad) >> pad;
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::ue(uint64_t& val)
{
  int k = 0;
  uint64_t prefix = 0;
  while (!readBit() && k < 64)
    prefix |= (uint64_t(1) << k++);

  uint64_t suffix = 0;
  while (k--)
    suffix |= (uint64_t(readBit()) << k);

  val = prefix + suffix;
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::se(int64_t& val)
{
  uint64_t mag;
  ue(mag);

  bool sign = mag & 1;
  mag = (mag + sign) >> 1;
  val = sign ? int64_t(mag) : -int64_t(mag);
}

//----------------------------------------------------------------------------
// todo: fix the sense here to match ue()

template<class InputIt>
void
BitDeserializer<InputIt>::uek(uint8_t k, uint64_t& val)
{
  uint64_t prefix = 0;
  while (!readBit() && k < 64)
    prefix |= (uint64_t(1) << k++);

  uint64_t suffix = 0;
  while (k--)
    suffix |= (uint64_t(readBit()) << k);

  val = prefix + suffix;
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::uss7(uint64_t& val)
{
  uint64_t acc = 0;
  for (bool cont = true; cont;) {
    cont = readBit();
    uint64_t lsb7;
    un(7, lsb7);
    acc = (acc << 7) + lsb7 + cont;
  }
  val = acc;
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::str(std::string& val)
{
  InputIt::byte_align();

  uint16_t len;
  uss7(len);
  if (len)
    strBytes(val, len);
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::strnz(std::string& val)
{
  InputIt::byte_align();

  uint16_t len_minus1;
  uss7(len_minus1);
  strBytes(val, len_minus1 + 1);
}

//----------------------------------------------------------------------------

template<class InputIt>
void
BitDeserializer<InputIt>::strBytes(std::string& val, size_t len)
{
  // todo: mark a decoding failure
  if (!InputIt::canRead(len * 8))
    return;

  val.resize(len);
  for (auto& c : val)
    un(8, c);
}

//----------------------------------------------------------------------------

template<class InputIt>
template<typename T>
void
BitDeserializer<InputIt>::b(T& val)
{
  bool bit;
  b(bit);
  val = static_cast<T>(bit);
}

//----------------------------------------------------------------------------

template<class InputIt>
template<typename T>
void
BitDeserializer<InputIt>::un(uint8_t n, T& val)
{
  uint64_t val64;
  un(n, val64);
  val = static_cast<T>(val64);
}

//----------------------------------------------------------------------------

template<class InputIt>
template<typename T>
void
BitDeserializer<InputIt>::sn(uint8_t n, T& val)
{
  int64_t val64;
  sn(n, val64);
  val = static_cast<T>(val64);
}

//----------------------------------------------------------------------------

template<class InputIt>
template<typename T>
void
BitDeserializer<InputIt>::ue(T& val)
{
  uint64_t val64;
  ue(val64);
  // NB: protect against overflowing a signed type
  if constexpr (std::is_signed_v<T>)
    val64 &= ~(1ull << (8 * sizeof(T) - 1));
  val = static_cast<T>(val64);
}

//----------------------------------------------------------------------------

template<class InputIt>
template<typename T>
void
BitDeserializer<InputIt>::se(T& val)
{
  int64_t val64;
  se(val64);
  val = static_cast<T>(val64);
}

//----------------------------------------------------------------------------

template<class InputIt>
template<typename T>
void
BitDeserializer<InputIt>::uek(uint8_t k, T& val)
{
  uint64_t val64;
  uek(k, val64);
  // NB: protect against overflowing a signed type
  if constexpr (std::is_signed_v<T>)
    val64 &= ~(1ull << (8 * sizeof(T) - 1));
  val = static_cast<T>(val64);
}

//----------------------------------------------------------------------------

template<class InputIt>
template<typename T>
void
BitDeserializer<InputIt>::uss7(T& val)
{
  uint64_t val64;
  uss7(val64);
  // NB: protect against overflowing a signed type
  if constexpr (std::is_signed_v<T>)
    val64 &= ~(1 << (8 * sizeof(T) - 1));
  val = static_cast<T>(val64);
}

//============================================================================

template<typename T> struct is_deserializer;

template<typename T>
struct is_deserializer<BitSerializer<T>> : std::false_type {};

template<typename T>
struct is_deserializer<BitDeserializer<T>> : std::true_type {};

template<typename T>
constexpr bool is_deserializer_v = is_deserializer<T>::value;

//----------------------------------------------------------------------------

template<typename T> struct is_serializer;

template<typename T>
struct is_serializer<BitSerializer<T>> : std::true_type {};

template<typename T>
struct is_serializer<BitDeserializer<T>> : std::false_type {};

template<typename T> constexpr bool is_serializer_v = is_serializer<T>::value;

//===========================================================================

}  // namespace pmc
