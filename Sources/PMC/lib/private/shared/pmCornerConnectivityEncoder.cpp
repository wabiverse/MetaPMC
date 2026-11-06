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

#include <lib/private/shared/pmCornerConnectivityEncoder.hpp>

namespace pmc {

void
CornerConnectivityEncoder::processEntry(
  const int32_t v0,
  std::vector<int32_t>& map,
  std::vector<int32_t>& imap,
  IndicesArithmeticEncoder& enc)
{
  assert(!_uniqueVertexPerEntry || map[v0] == -1);
  int32_t index;
  if (_uniqueVertexPerEntry || map[v0] == STATE_UNPROCESSED) {
    if (!_uniqueVertexPerEntry && _indexCounter != 0) {
      enc.encodeIndexIsNew(true);
    }
    index = _indexCounter++;
    map[v0] = index;
    imap[index] = v0;
  } else {
    index = map[v0];
    if (_indexCounter < _valuesCount) {
      enc.encodeIndexIsNew(false);
    }
    const auto indexDelta = _indexCounter - 1 - index;
    enc.encodeIndexDelta(indexDelta, _prevIndexDelta, _indexCounter);
    _prevIndexDelta = indexDelta;
  }
  assert(_indexCounter <= _valuesCount);

  _log << "\t v0=" << index << "\n";
}

//----------------------------------------------------------------------------//

void
CornerConnectivityEncoder::processRemainingEntries(
  std::vector<int32_t>& map, std::vector<int32_t>& imap)
{
  // make sure all entries are mapped
  if (_indexCounter < _valuesCount) {
    for (int32_t index = 0; index < _valuesCount; ++index) {
      if (map[index] == -1) {
        map[index] = _indexCounter;
        imap[_indexCounter] = index;
        ++_indexCounter;
      }
    }
  }
  assert(_indexCounter == _valuesCount);
}

Error
CornerConnectivityEncoder::encode(
  const GeometryContext& geomCtx,
  const bool useDedupCt,
  const GeometryReorderingInfo& geomReordering,
  ReorderingInfo& reordering,
  IndicesArithmeticEncoder& enc)
{
  return encodeWithGeomIndices(
    geomCtx, useDedupCt, geomReordering, reordering, enc);
}

//----------------------------------------------------------------------------//

Error
CornerConnectivityCornerBasedEncoder::encodeWithGeomIndices(
  const GeometryContext& geomCtx,
  const bool useDedupCt,
  const GeometryReorderingInfo& geomReordering,
  ReorderingInfo& reordering,
  IndicesArithmeticEncoder& enc)
{
  _log << "vertex to indices mapping\n";
  _geomCornerTable =
    useDedupCt ? &geomCtx.cornerTableDedup() : &geomCtx.cornerTable();

  const auto cornerCount = _geomCornerTable->cornerCount();
  const auto& indices = _indices;
  auto& map = reordering.map();
  auto& imap = reordering.inverseMap();
  _cornerStates.assign(_geomCornerTable->cornerCount(), false);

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

      const auto v0 = indices[_geomCornerTable->index(c)];
      _cornerStates[c] = true;
      processEntry(v0, map, imap, enc);
      const int32_t cornersToSeam = processLeftAdjacentCorners(c, v0, map, enc);
      processRightAdjacentCorners(c, v0, map, cornersToSeam, enc);
    }
  }

  processRemainingEntries(map, imap);
  return Error::OK;
}

int32_t
CornerConnectivityCornerBasedEncoder::processLeftAdjacentCorners(
  const int32_t c0,
  const int32_t v0,
  const std::vector<int32_t>& map,
  IndicesArithmeticEncoder& enc)
{
  int visitedCornersCount = 0;
  const auto& indices = _indices;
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
      return false;
    }

    _log << "\t\t c1=" << c1 << ' ' << _geomCornerTable->next(c1) << ' '
         << _geomCornerTable->previous(c1) << '\n';

    const auto nc = _geomCornerTable->next(c);
    assert(nc >= 0);
    if (!_geomCornerTable->edgeTag(nc)) {  // non-virtual edge
      const auto a1 = indices[_geomCornerTable->index(c1)];
      const auto pc = _geomCornerTable->previous(c);
      assert(pc >= 0);
      const auto pc1 = _geomCornerTable->next(c1);
      assert(pc1 >= 0);
      const auto isSameIndex = a1 == v0;
      const auto pcVisited = _cornerStates[pc];
      const auto pc1Visited = _cornerStates[pc1];
      const auto ctxIdx = pcVisited || pc1Visited ? 1 : 0;
      const auto isSameIndex0 = pcVisited && pc1Visited
        && indices[_geomCornerTable->index(pc)]
          == indices[_geomCornerTable->index(pc1)];

      enc.encodeIndexIsSame(isSameIndex ^ isSameIndex0, ctxIdx);

      if (pcVisited || pc1Visited) {
        _log << "\t\t edge=(c=" << c << ", pc=" << nc << '{'
             << (pcVisited ? map[indices[_geomCornerTable->index(pc)]] : -1)
             << "}, pc1=" << pc1 << '{'
             << (pc1Visited ? map[indices[_geomCornerTable->index(pc1)]] : -1)
             << '}' << ") same=" << isSameIndex << " same0=" << isSameIndex0
             << '\n';
      } else {
        _log << "\t\t edge=(" << c << ',' << pc << ") same=" << isSameIndex
             << '\n';
      }

      visitedCornersCount++;
      if (!isSameIndex) {
        return visitedCornersCount;
      }
    }

    assert(indices[_geomCornerTable->index(c1)] == v0);
    _cornerStates[c1] = true;
    c = c1;
  }
  return 0;
}

void
CornerConnectivityCornerBasedEncoder::processRightAdjacentCorners(
  const int32_t c0,
  const int32_t v0,
  const std::vector<int32_t>& map,
  int32_t visitedCornersCount,
  IndicesArithmeticEncoder& enc)
{
  const auto& indices = _indices;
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
      return;
    }

    _log << "\t\t c1=" << c1 << ' ' << _geomCornerTable->next(c1) << ' '
         << _geomCornerTable->previous(c1) << '\n';

    const auto pc = _geomCornerTable->previous(c);
    assert(pc >= 0);
    if (!_geomCornerTable->edgeTag(pc)) {  // non-virtual edge
      const auto a1 = indices[_geomCornerTable->index(c1)];
      const auto nc = _geomCornerTable->next(c);
      assert(nc >= 0);
      const auto nc1 = _geomCornerTable->previous(c1);
      assert(nc1 >= 0);
      const auto isSameIndex = a1 == v0;
      const auto ncVisited = _cornerStates[nc];
      const auto nc1Visited = _cornerStates[nc1];

      // If the left reached seam we encode the isSameIndex into a special
      // context because it is more likely to be on a seam as well.
      // We use up to 'kNumSeamContexts' where the actual context index
      // is equal to the number of visited right adjacent corners.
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

      enc.encodeIndexIsSame(isSameIndex ^ isSameIndex0, ctxIdx);

      if (ncVisited || nc1Visited) {
        _log << "\t\t edge=(c=" << c << ", nc=" << nc << '{'
             << (ncVisited ? map[indices[_geomCornerTable->index(nc)]] : -1)
             << "}, nc1=" << nc1 << '{'
             << (nc1Visited ? map[indices[_geomCornerTable->index(nc1)]] : -1)
             << '}' << ") same=" << isSameIndex << " same0=" << isSameIndex0
             << '\n';

      } else {
        _log << "\t\t edge=(" << c << ',' << nc << ") same=" << isSameIndex
             << '\n';
      }
      visitedCornersCount += visitedCornersCount > 0;
      if (!isSameIndex) {
        return;
      }
    }

    assert(indices[_geomCornerTable->index(c1)] == v0);
    _cornerStates[c1] = true;
    c = c1;
  }
}

}  // namespace pmc
