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

#pragma once

#include <lib/private/pmCornerTable.hpp>

namespace pmc {

// Helper class that can be used to access vertex data on a polygonal face
// stored in a `CornerTable`.
class CornerTableFaceVertexAccessor {
 public:
  // Creates an accessor for a `localVertexIndex` of a given `faceIndex`.
  CornerTableFaceVertexAccessor(const CornerTable& ct, int32_t faceIndex, int32_t localVertexIndex);

  // Returns the vertex index of this face vertex.
  int32_t vertex() const;

  // Returns the index of this vertex in the parent indices array.
  int32_t index() const;

  // Returns the left or right most corner of this vertex on a given face.
  // That is any subseqent swingLeft, or swingRight respectively would cross
  // the face boundary.
  int32_t leftMostCorner() const;
  int32_t rightMostCorner() const;
 private:
  // Returns a corner of this vertex.
  int32_t corner() const;

  const CornerTable& _ct;
  int32_t _faceIndex;
  int32_t _localIndex;

  int32_t _trianglesCount;
  int32_t _faceDegree;
};

}  // namespace pmc