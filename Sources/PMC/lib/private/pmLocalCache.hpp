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

#include <cassert>
#include <cstdint>

namespace pmc {

template<int32_t Log2Size>
class LocalCache {
  static const int32_t SIZE = (1 << Log2Size);
  static const int32_t MASK = SIZE - 1;

public:
  explicit LocalCache(const int32_t v0 = 0) { init(v0); }

  void init(const int32_t v0)
  {
    for (int32_t k = 0; k < SIZE; ++k) {
      _values[k] = v0;
    }
    _index = SIZE;
  }

  void push(const int32_t v)
  {
    const auto lastValue = _values[(_index - 1) & MASK];
    if (lastValue != v) {
      _values[_index++ & MASK] = v;
    }
  }

  int32_t get(const int32_t i) const
  {
    assert(i >= 0 && i < SIZE);
    return _values[(_index - i - 1) & MASK];
  }

  int32_t find(const int32_t v) const
  {
    for (int32_t i = 0; i < SIZE; ++i) {
      if (get(i) == v) {
        return i;
      }
    }
    return -1;
  }

private:
  int32_t _index = 0;
  int32_t _values[SIZE];
};

}  // namespace pmc
