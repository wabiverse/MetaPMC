/*
 * Copyright (c) 2024, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause Clear
 * License was not distributed with this source code in the LICENSE file, you
 * can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If the
 * Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */

#pragma once

#include <span>
#include <vector>

namespace xtd {

//============================================================================
// Some extra help for environments that don't support ranges/concepts

template<typename T>
std::span<T>
as_span(std::vector<T>& vec)
{
  return std::span(vec.begin(), vec.size());
}

//----------------------------------------------------------------------------

template<typename T>
std::span<const T>
as_span(const std::vector<T>& vec)
{
  return std::span(vec.cbegin(), vec.size());
}

//============================================================================

}  // namespace xtd
