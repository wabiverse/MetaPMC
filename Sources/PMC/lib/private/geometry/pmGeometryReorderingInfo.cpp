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

#include <lib/private/geometry/pmGeometryReorderingInfo.hpp>

namespace pmc {
Error
GeometryReorderingInfo::init(
  const int32_t vertexCount, const int32_t faceCount, const int32_t indexCount)
{
  _vmap.assign(vertexCount, -1);
  _fmap.assign(faceCount, -1);
  _ifmap.resize(faceCount);
  _ivmap.resize(vertexCount);
  _frot.resize(faceCount);
  _cmap.resize(indexCount);
  _fmapCR.clear();
  _ifmapCR.clear();
  return Error::OK;
}

Error
GeometryReorderingInfo::computeFaceReorderingConnReg(
  const GeometryContext& geomCtx)
{
  const auto& triangleToQuad = geomCtx.triangleToQuad();
  const auto& irregularEdges = geomCtx.irregularEdges();
  const auto codedFaceCount = geomCtx.codedFaceCount();
  const auto reconFaceCount = geomCtx.reconFaceCount();
  const auto quadCount = int32_t(irregularEdges.size());
  _fmapCR.resize(reconFaceCount);
  _ifmapCR.resize(reconFaceCount);

  // f0: the index of a face in the original mesh
  // f1: the index of a face in the regularized mesh
  // f2: the index of a face in the decoded regularized mesh
  // f3: the index of a face in the decoded original mesh
  std::vector<std::list<int32_t>> f2Tof3(codedFaceCount);
  for (int32_t f2 = 0, f3 = 0; f2 < codedFaceCount; ++f2) {
    f2Tof3[f2].push_back(f3++);
    if (_ifmap[f2] < quadCount) {
      f2Tof3[f2].push_back(f3++);
    }
  }

  for (int32_t f1 = 0; f1 < quadCount; ++f1) {
    const auto& irregularEdge = irregularEdges[f1];
    const auto f0A = irregularEdge[0];
    const auto f0B = irregularEdge[2];
    const auto f2 = _fmap[f1];
    const auto& f3AB = f2Tof3[f2];
    assert(f3AB.size() == 2);
    const auto rot = _frot[f1];
    int32_t f3A, f3B;
    if (rot == 0 || rot == 3) {
      f3A = f3AB.front();
      f3B = f3AB.back();
    } else {
      f3A = f3AB.back();
      f3B = f3AB.front();
    }
    _fmapCR[f0A] = f3A;
    _fmapCR[f0B] = f3B;
    _ifmapCR[f3A] = f0A;
    _ifmapCR[f3B] = f0B;
  }

  auto faceCounter = quadCount;
  for (int32_t f0 = 0; f0 < reconFaceCount; ++f0) {
    if (triangleToQuad[f0] >= 0) {
      continue;
    }
    auto f1 = faceCounter++;
    auto f2 = _fmap[f1];
    assert(f2Tof3[f2].size() == 1);
    auto f3 = f2Tof3[f2].front();
    _fmapCR[f0] = f3;
    _ifmapCR[f3] = f0;
  }

  return Error::OK;
}

}  // namespace pmc
