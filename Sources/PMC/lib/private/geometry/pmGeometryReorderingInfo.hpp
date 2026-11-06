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
#include <lib/private/pmAdjacency.hpp>
#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmMath.hpp>
#include <lib/public/pmc/pmCodec.hpp>

namespace pmc {

class GeometryReorderingInfo {
public:
  Error init(const int32_t vertexCount, const int32_t faceCount, const int32_t indexCount);

  Error computeFaceReorderingConnReg(const GeometryContext& geomCtx);

  const std::vector<int32_t>& faceMap() const { return _fmap; }

  const std::vector<int32_t>& inverseFaceMap() const { return _ifmap; }

  const std::vector<int32_t>& vertexMap() const { return _vmap; }

  const std::vector<int32_t>& inverseVertexMap() const { return _ivmap; }

  const std::vector<int32_t>& faceIndicesRotations() const { return _frot; }

  const std::vector<int32_t>& cornerMap() const { return _cmap; }

  const std::vector<int32_t>& faceMapCR() const { return _fmapCR; }

  const std::vector<int32_t>& inverseFaceMapCR() const { return _ifmapCR; }

  std::vector<int32_t>& faceMap() { return _fmap; }

  std::vector<int32_t>& inverseFaceMap() { return _ifmap; }

  std::vector<int32_t>& vertexMap() { return _vmap; }

  std::vector<int32_t>& inverseVertexMap() { return _ivmap; }

  std::vector<int32_t>& faceIndicesRotations() { return _frot; }

  std::vector<int32_t>& cornerMap() { return _cmap; }

  std::vector<int32_t>& faceMapCR() { return _fmapCR; }

  std::vector<int32_t>& inverseFaceMapCR() { return _ifmapCR; }

private:
  /** Face map indicating for each face of index f 
    * its new index after decoding _fmap[f] */
  std::vector<int32_t> _fmap;

  /** Vertex map indicating for each vertex of index v 
    * its new index after decoding _vmap[v] */
  std::vector<int32_t> _vmap;

  /** Inverse vertex map indicating for each vertex of index v
    * after decoding its index before decoding _ivmap[v] */
  std::vector<int32_t> _ivmap;

  /** Inverse face map indicating for each face of index f
    * after decoding its index before decoding _ifmap[v] */
  std::vector<int32_t> _ifmap;

  /** Face index rotation indicating for each face of index f
    * the rotation applied to its indices after decoding _ifmap[v] */
  std::vector<int32_t> _frot;

  /** Corner map indicating for each corner of index c
    * its new index after decoding _cmap[c] */
  std::vector<int32_t> _cmap;

  /** Face map indicating for connectivity regularization */
  std::vector<int32_t> _fmapCR;

  /** Inverse face map indicating for connectivity regularization */
  std::vector<int32_t> _ifmapCR;
};

}  // namespace pmc
