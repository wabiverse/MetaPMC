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

#include <lib/private/attribute/pmAttributePredictor.hpp>
#include <lib/private/attribute/pmSparseAttributeContext.hpp>

namespace pmc {

class SparseAttributeLinearPredictor : public AttributePredictor {
public:
  explicit SparseAttributeLinearPredictor(const AttributeContext& attributeCtx)
    : AttributePredictor(attributeCtx)
  {}
  ~SparseAttributeLinearPredictor() = default;

  PredictionConfig computePredictors(
    const int32_t attrIndex, AttributePredictorSet& predSet) const override;

protected:
  void updateSinglewayPredictionCosts(const int32_t attrIndex) override;

  void updateMultiwayPredictionCosts(const int32_t attrIndex) override;
};

class SparseAttributeCreaseIndicesPredictor {
public:
  explicit SparseAttributeCreaseIndicesPredictor(
    const SparseAttributeContext& attributeCtx)
    : _attrCtx(attributeCtx)
  {}
  ~SparseAttributeCreaseIndicesPredictor() = default;

  void computePredictors(std::vector<int32_t>& predictions);

  void resetCache(const int32_t index) {
    _cache.init(-1);
    _cache.push(index);
  }

  void addToCache(const int32_t index) { _cache.push(index); }

  int32_t countCached(const int32_t n = 3) const {
    int32_t count = 0;
    for (int32_t i = 0; i < n; ++i) {
      if (_cache.get(i) < 0) {
        return count;
      }
      ++count;
    }
    return count;
  }

private:
  const SparseAttributeContext& _attrCtx;
  LocalCache<2> _cache;
};

}  // namespace pmc

