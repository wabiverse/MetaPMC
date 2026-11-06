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

#include <lib/private/shared/pmCornerConnectivityDecoder.hpp>

namespace pmc {

int32_t
CornerConnectivityDecoder::processEntry(
  IndicesArithmeticDecoder& dec)
{
  const auto indexIsNew = _uniqueVertexPerEntry || _indexCounter == 0
    ? true
    : (_indexCounter >= _valuesCount ? false : dec.decodeIndexIsNew());

  int32_t v0;
  if (indexIsNew) {
    v0 = _indexCounter++;
  } else {
    const auto indexDelta =
      dec.decodeIndexDelta(_prevIndexDelta, _indexCounter);
    v0 = _indexCounter - 1 - indexDelta;
    _prevIndexDelta = indexDelta;
  }

  _log << "\t v0=" << v0 << '\n';

  return v0;
}

Error
CornerConnectivityDecoder::decode(
  const GeometryContext& geomCtx,
  const bool useDedupCt,
  IndicesArithmeticDecoder& dec,
  std::vector<int32_t>& indices)
{
  return decodeWithGeomIndices(geomCtx, useDedupCt, dec, indices);
}

//----------------------------------------------------------------------------//

Error
CornerConnectivityCornerBasedDecoder::decodeWithGeomIndices(
  const GeometryContext& geomCtx,
  const bool useDedupCt,
  IndicesArithmeticDecoder& dec,
  std::vector<int32_t>& indices)
{
  _log << "vertex to indices mapping\n";
  _geomCornerTable =
    useDedupCt ? &geomCtx.cornerTableDedup() : &geomCtx.cornerTable();

  const auto cornerCount = _geomCornerTable->cornerCount();
  const auto indexCount = indices.size();
  assert(indexCount == geomCtx.codedIndexCount());
  _cornerStates.assign(cornerCount, false);
  indices.assign(indexCount, -1);
  for (int32_t c0 = 0; c0 < cornerCount; ++c0) {
    _log << "\t c0=" << c0 << ' ' << _geomCornerTable->next(c0) << ' '
          << _geomCornerTable->previous(c0) << '\n';

    if (_cornerStates[c0]) {
      continue;
    }
    _cornerStack.push_back(c0);
    while (!_cornerStack.empty()) {
      // Process connected component.
      int32_t c = _cornerStack.back();
      _cornerStack.pop_back();
      if (_cornerStates[c]) {
        continue;
      }

      _cornerStates[c] = true;

      const auto v0 = processEntry(dec);
      indices[_geomCornerTable->index(c)] = v0;
      const int32_t cornersToSeam = processLeftAdjacentCorners(c, v0, dec, indices);
      processRightAdjacentCorners(c, v0, cornersToSeam, dec, indices);
    }
  }

  return Error::OK;
}

inline int32_t
CornerConnectivityCornerBasedDecoder::processLeftAdjacentCorners(
  const int32_t c0,
  const int32_t v0,
  IndicesArithmeticDecoder& dec,
  std::vector<int32_t>& indices)
{
  int32_t visitedCornersCount = 0;
  auto c = c0;
  while (1) {
    // Don't process the first corner as it will be processed in the
    // processRightAdjacentCorners.
    if (_useTraversal && c != c0) {
      // Insert other corners of the processed triangle on the stack.
      // This ensures we traverse connected components first.
      for (int32_t tc :
           {_geomCornerTable->next(c), _geomCornerTable->previous(c)}) {
        if (!_cornerStates[tc]) {
          _cornerStack.push_back(tc);
        }
      }
    }
    const auto c1 = _geomCornerTable->swingLeft(c);
    if (c1 < 0 || _cornerStates[c1]) {
      break;
    }

    _log << "\t\t c1=" << c1 << ' ' << _geomCornerTable->next(c1) << ' '
         << _geomCornerTable->previous(c1) << '\n';

    const auto nc = _geomCornerTable->next(c);
    assert(nc >= 0);
    if (!_geomCornerTable->edgeTag(nc)) {  // non-virtual edge
      const auto pc = _geomCornerTable->previous(c);
      assert(pc >= 0);
      const auto pc1 = _geomCornerTable->next(c1);
      assert(pc1 >= 0);
      const auto pcVisited = _cornerStates[pc];
      const auto pc1Visited = _cornerStates[pc1];
      const auto ctxIdx = pcVisited || pc1Visited ? 1 : 0;
      const auto isSameIndex0 = pcVisited && pc1Visited
        && indices[_geomCornerTable->index(pc)]
          == indices[_geomCornerTable->index(pc1)];

      const bool isSameIndex = dec.decodeIndexIsSame(ctxIdx) ^ isSameIndex0;

      if (pcVisited && pc1Visited) {
        _log << "\t\t edge=(c=" << c << ", pc=" << nc << '{'
             << (pcVisited ? indices[_geomCornerTable->index(pc)] : -1)
             << "}, pc1=" << pc1 << '{'
             << (pc1Visited ? indices[_geomCornerTable->index(pc1)] : -1)
             << '}' << ") same=" << isSameIndex << " same0=" << isSameIndex0
             << '\n';

      } else {
        _log << "\t\t edge=(" << c << ',' << pc
             << ") same=" << isSameIndex << '\n';
      }

      visitedCornersCount++;
      if (!isSameIndex) {
        return visitedCornersCount;
      }
    }

    _cornerStates[c1] = true;
    indices[_geomCornerTable->index(c1)] = v0;
    c = c1;
  }
  return 0;
}

inline void
CornerConnectivityCornerBasedDecoder::processRightAdjacentCorners(
  const int32_t c0,
  const int32_t v0,
  int32_t visitedCornersCount,
  IndicesArithmeticDecoder& dec,
  std::vector<int32_t>& indices)
{
  auto c = c0;
  while (1) {
    if (_useTraversal) {
      for (int32_t tc :
           {_geomCornerTable->previous(c), _geomCornerTable->next(c)}) {
        if (!_cornerStates[tc]) {
          _cornerStack.push_back(tc);
        }
      }
    }
    const auto c1 = _geomCornerTable->swingRight(c);
    if (c1 < 0 || _cornerStates[c1]) {
      break;
    }

    _log << "\t\t c1=" << c1 << ' ' << _geomCornerTable->next(c1) << ' '
         << _geomCornerTable->previous(c1) << '\n';

    const auto pc = _geomCornerTable->previous(c);
    if (!_geomCornerTable->edgeTag(pc)) {  // non-virtual edge
      const auto nc = _geomCornerTable->next(c);
      assert(nc >= 0);
      const auto nc1 = _geomCornerTable->previous(c1);
      assert(nc1 >= 0);
      const auto ncVisited = _cornerStates[nc];
      const auto nc1Visited = _cornerStates[nc1];

      const auto ctxIdx = ncVisited || nc1Visited
        ? 1
        : (visitedCornersCount == 0
             ? 0
             : clamp(
                 1 + visitedCornersCount, 2,
                 1 + IndicesArithmeticCodingContext::kNumSeamContexts));
      const auto isSameIndex0 = ncVisited && nc1Visited
        && indices[_geomCornerTable->index(nc)]
          == indices[_geomCornerTable->index(nc1)];

      const bool isSameIndex = dec.decodeIndexIsSame(ctxIdx) ^ isSameIndex0;

      if (ncVisited || nc1Visited) {
        _log << "\t\t edge=(c=" << c << ", nc=" << nc << '{'
             << (ncVisited ? indices[_geomCornerTable->index(nc)] : -1)
             << "}, nc1=" << nc1 << '{'
             << (nc1Visited ? indices[_geomCornerTable->index(nc1)] : -1)
             << '}' << ") same=" << isSameIndex << " same0=" << isSameIndex0
             << '\n';
      } else {
        _log << "\t\t edge=(" << c << ',' << nc
             << ") same=" << isSameIndex << '\n';
      }
      visitedCornersCount += visitedCornersCount > 0;
      if (!isSameIndex) {
        break;
      }
    }

    _cornerStates[c1] = true;
    indices[_geomCornerTable->index(c1)] = v0;
    c = c1;
  }
}

}  // namespace pmc
