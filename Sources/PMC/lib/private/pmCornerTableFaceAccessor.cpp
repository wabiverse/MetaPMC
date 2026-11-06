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

#include <lib/private/pmCornerTableFaceAccessor.hpp>

namespace pmc {

CornerTableFaceVertexAccessor::CornerTableFaceVertexAccessor(
  const CornerTable& ct, int32_t faceIndex, int32_t localVertexIndex)
  : _ct(ct)
{
  _faceIndex = faceIndex;
  _localIndex = localVertexIndex;

  _faceDegree = ct.faceDegree(ct.firstFaceCornerIndex(faceIndex));
  _trianglesCount = _faceDegree - 2;
}

int32_t
CornerTableFaceVertexAccessor::corner() const
{
  // Triangles are stored in a fan starting from the _localIndex == 0.
  // This function returns any corner that is located at the _localIndex.
  if (_localIndex == 0) {
    return _ct.firstFaceCornerIndex(_faceIndex);
  }
  if (_localIndex == _faceDegree - 1) {
    return _ct.firstFaceCornerIndex(_faceIndex) + 3 * (_trianglesCount - 1)
      + 2;
  }
  const int32_t localTriangleIndex = _localIndex - 1;

  return _ct.firstFaceCornerIndex(_faceIndex) + 3 * localTriangleIndex + 1;
}

int32_t
CornerTableFaceVertexAccessor::vertex() const
{
  return _ct.vertex(corner());
}

int32_t
CornerTableFaceVertexAccessor::index() const
{
  return _ct.index(corner());
}

int32_t
CornerTableFaceVertexAccessor::leftMostCorner() const
{
  const int32_t firstCorner = _ct.firstFaceCornerIndex(_faceIndex);
  if (_localIndex == 0) {
    return firstCorner + (_trianglesCount - 1) * 3;
  }
  if (_localIndex == 1) {
    return firstCorner + 1;
  }
  return firstCorner + 2 + 3 * (_localIndex - 2);
}

int32_t
CornerTableFaceVertexAccessor::rightMostCorner() const
{
  const int32_t firstCorner = _ct.firstFaceCornerIndex(_faceIndex);
  if (_localIndex == 0) {
    return firstCorner;
  }
  if (_localIndex == _faceDegree - 1) {
    return firstCorner + _trianglesCount * 3 - 1;
  }
  return firstCorner + 1 + 3 * (_localIndex - 1);
}

}  // namespace pmc