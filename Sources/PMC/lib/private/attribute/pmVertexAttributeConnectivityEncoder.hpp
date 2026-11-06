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

#include <lib/private/attribute/pmVertexAttributeContext.hpp>
#include <lib/private/shared/pmIndicesArithmeticEncoder.hpp>
#include <lib/private/shared/pmReorderingInfo.hpp>
#include <lib/private/geometry/pmGeometryContext.hpp>
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class VertexAttributeConnectivityEncoder {
public:
  explicit VertexAttributeConnectivityEncoder(
    VertexAttributeContext& attributeCtx)
    : _attrCtx(attributeCtx)
  {}
  virtual ~VertexAttributeConnectivityEncoder() = default;
  virtual Error init();
  void setLog(LogStream& log) { _log.rdbuf(log.rdbuf()); }

  virtual Error encode(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    ReorderingInfo& attrReordering,
    IndicesArithmeticEncoder& enc) = 0;

protected:
  VertexAttributeContext& _attrCtx;

  LogStream _log {nullptr};
};

class VertexAttributeConnectivityVertexBasedEncoder : public VertexAttributeConnectivityEncoder {
public:
  explicit VertexAttributeConnectivityVertexBasedEncoder(
    VertexAttributeContext& attributeCtx)
    : VertexAttributeConnectivityEncoder(attributeCtx)
  {}
  ~VertexAttributeConnectivityVertexBasedEncoder() = default;

  Error encode(
    const GeometryContext& geomCtx,
    const GeometryReorderingInfo& geomReordering,
    ReorderingInfo& attrReordering,
    IndicesArithmeticEncoder& enc) override final;

};

class VertexAttributeConnectivityCornerBasedEncoder : public VertexAttributeConnectivityEncoder {
  public:
    explicit VertexAttributeConnectivityCornerBasedEncoder(
    VertexAttributeContext& attributeCtx, bool useTraversal)
      : VertexAttributeConnectivityEncoder(attributeCtx), _useTraversal(useTraversal)
    {}
    ~VertexAttributeConnectivityCornerBasedEncoder() = default;

    Error encode(
      const GeometryContext& geomCtx,
      const GeometryReorderingInfo& geomReordering,
      ReorderingInfo& attrReordering,
      IndicesArithmeticEncoder& enc) override final;
  private:
    bool _useTraversal = false;
  };


}  // namespace pmc
