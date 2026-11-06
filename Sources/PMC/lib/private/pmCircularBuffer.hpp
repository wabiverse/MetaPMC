/*
 * Copyright (c) 2025, Alliance for Open Media. All rights reserved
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

namespace pmc {

// Circular buffer for storing at most `capacity` of the most recently pushed
// values of type `T`.
template<typename T, int32_t capacity> class CircularBuffer {
private:
  T _data[capacity];
  int32_t _next;
  int32_t _size;

public:
  CircularBuffer() { init(); }

  int32_t size() const { return _size; }

  void init()
  {
    _size = 0;
    _next = 0;
  }

  // Adds `value` to the circular buffer. If the buffer is already at full
  // capacity, then the oldest stored value discarded.
  void push(const T& value)
  {
    _data[_next] = value;
    _next = (_next + 1) % capacity;
    if (_size < capacity) {
      _size++;
    }
  }

  // Returns value at `index`. The most recent value is returned when the
  // `index` is zero, etc.
  T get(int index) const
  {
    assert(index >= 0);
    assert(index < _size);
    return _data[(_next - 1 - index + capacity) % capacity];
  }
};

// Returns a vector populated with the most recent values for components with
// consistent history of the past three values. Components with inconsistent
// or small historic values are populated with zeros.
template<typename T, int32_t capacity>
T
computeExpectedValue(
  const CircularBuffer<T, capacity>& buffer, const int numComponents)
{
  assert(buffer.size() >= 3);
  T expectedValue(0);
  for (int i = 0; i < numComponents; i++) {
    const int64_t a = buffer.get(2)[i];
    const int64_t b = buffer.get(1)[i];
    const int64_t c = buffer.get(0)[i];
    const int64_t avg3 = a + b + c;
    if (std::abs(avg3) <= 6) {
      // The average value is too small to confidently expect a non-zero value.
      continue;
    }
    const int64_t var6 = varianceTimesSix(a, b, c);
    if (2 * avg3 * avg3 <= 27 * var6) {
      // The variance is too high.
      continue;
    }
    const int32_t mostRecent = c;
    expectedValue[i] = mostRecent;
  }
  return expectedValue;
}

}  // namespace pmc
