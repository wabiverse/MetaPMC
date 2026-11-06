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
#include <lib/private/shared/pmIndicesArithmeticDecoder.hpp>
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmLogStream.hpp>

namespace pmc {

class VertexAttributeConnectivityDecoder {
public:
  explicit VertexAttributeConnectivityDecoder(
    const VertexAttributeContext& attributeCtx)
    : _attrCtx(attributeCtx)
  {}
  virtual ~VertexAttributeConnectivityDecoder() = default;

  virtual Error init();

  virtual Error decode(
    const GeometryContext& geomCtx,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& vertexToAttributeMap,
    std::vector<int32_t>& attributeToVertexMap) = 0;

  void setLog(LogStream& log) { _log.rdbuf(log.rdbuf()); }

protected:
  const VertexAttributeContext& _attrCtx;

  LogStream _log {nullptr};
};

class VertexAttributeConnectivityVertexBasedDecoder
  : public VertexAttributeConnectivityDecoder {
public:
  explicit VertexAttributeConnectivityVertexBasedDecoder(
    const VertexAttributeContext& attributeCtx)
    : VertexAttributeConnectivityDecoder(attributeCtx)
  {}

  Error decode(
    const GeometryContext& geomCtx,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& vertexToAttributeMap,
    std::vector<int32_t>& attributeToVertexMap) override final;
};

class VertexAttributeConnectivityCornerBasedDecoder
  : public VertexAttributeConnectivityDecoder {
public:
  explicit VertexAttributeConnectivityCornerBasedDecoder(
    const VertexAttributeContext& attributeCtx, bool useTraversal)
      : VertexAttributeConnectivityDecoder(attributeCtx), _useTraversal(useTraversal)
  {}

  Error decode(
    const GeometryContext& geomCtx,
    IndicesArithmeticDecoder& dec,
    std::vector<int32_t>& vertexToAttributeMap,
    std::vector<int32_t>& attributeToVertexMap) override final;

  private:
  bool _useTraversal = false;
};

}  // namespace pmc
