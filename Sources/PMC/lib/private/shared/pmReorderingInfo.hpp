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

#include <lib/public/pmc/pmCodec.hpp>
#include <lib/private/pmCodecPrivate.hpp>

#include <vector>

namespace pmc {

class ReorderingInfo {
public:
  Error init(const int32_t valuesCount);

  const std::vector<int32_t>& map() const { return _map; }
  std::vector<int32_t>& map() { return _map; }

  const std::vector<int32_t>& inverseMap() const { return _imap; }
  std::vector<int32_t>& inverseMap() { return _imap; }

private:
  std::vector<int32_t> _map;
  std::vector<int32_t> _imap;
};

}  // namespace pmc
