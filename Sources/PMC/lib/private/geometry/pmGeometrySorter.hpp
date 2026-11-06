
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

#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmMortonCodes.hpp>

#include <algorithm>

namespace pmc {

class GeometryBaseSorter {
public:
  explicit GeometryBaseSorter(const GeometryContext& geometryCtx)
    : _geomCtx(geometryCtx)
  {}
  virtual ~GeometryBaseSorter() = default;

  virtual Error init() = 0;
  virtual int32_t vertexIndex(const int32_t index) const = 0;

protected:
  struct VertexOrderInfo {
    int64_t priority;
    int32_t index;
    bool operator<(const VertexOrderInfo& rhs) const
    {
      //      return priority < rhs.priority;
      return priority != rhs.priority ? priority < rhs.priority
                                      : index < rhs.index;
    }
  };

  const GeometryContext& _geomCtx;
};

class GeometrySkipSorter : public GeometryBaseSorter {
public:
  explicit GeometrySkipSorter(const GeometryContext& geometryCtx)
    : GeometryBaseSorter(geometryCtx)
  {}

  virtual Error init() override { return Error::OK; }

  int32_t vertexIndex(const int32_t index) const override final
  {
    return index;
  };
};

class GeometryMortonSorter : public GeometryBaseSorter {
public:
  explicit GeometryMortonSorter(const GeometryContext& geometryCtx)
    : GeometryBaseSorter(geometryCtx)
  {}

  Error init() override final
  {
    const auto vertexCount = _geomCtx.positions().size();
    const auto& positions = _geomCtx.positions();
    _vertices.resize(vertexCount);
    for (int32_t v = 0; v < vertexCount; ++v) {
      const auto& pos = positions[v];
      auto& vertex = _vertices[v];
      vertex.priority = mortonCode(pos[0], pos[1], pos[2]);
      vertex.index = v;
    }
    std::stable_sort(_vertices.begin(), _vertices.end());
    return Error::OK;
  }

  int32_t vertexIndex(const int32_t index) const override final
  {
    assert(index >= 0 && index < int32_t(_vertices.size()));
    return _vertices[index].index;
  };

private:
  std::vector<VertexOrderInfo> _vertices;
};

}  // namespace pmc
