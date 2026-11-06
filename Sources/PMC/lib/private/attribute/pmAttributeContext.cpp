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

#include <lib/private/attribute/pmAttributeContext.hpp>
#include <lib/private/pmCornerTableFaceAccessor.hpp>

namespace pmc {

void
AttributeContext::setCoordSystem(
  const AttributeMeshpartInfo& info,
  const AVec& origin,
  const AVec& valueMax)
{
  _origin = origin;
  _valueMax = valueMax;
  for (int32_t k = 0; k < info.componentsPerVector; ++k)
    _directBits[k] = xtd::bit_width(uint32_t(valueMax[k]));

  // Determine the value of one in the original coordinate system
  _oneOcs = info.coordSys ? int(std::round(float(info.coordSys->scale))) : 1;
}

Error
AttributeContext::init(
  const AttributeMeshpartInfo& info,
  const GeometryContext& geomCtx)
{
  _meshpartInfo = info;
  _attributes.resize(info.vectorCount * info.componentsPerVector);

  if (info.sparse) {
    _indices.resize(info.indexCount);
  } else if (info.scope == AttributeScope::VERTEX) {
    _indices.resize(geomCtx.reconVertexCount());
  } else if (info.scope == AttributeScope::CORNER) {
    _indices.resize(geomCtx.codedIndexCount());
  } else if (info.scope == AttributeScope::FACE) {
    _indices.resize(geomCtx.codedFaceCount());
  } else {
    assert(0);
  }

  _geomCtx = &geomCtx;

  return Error::OK;
}

Error
AttributeContext::initState()
{
  _status.assign(vectorCount(), false);
  _accurateResidualHistory.init();
  return Error::OK;
}

GVec
AttributeContext::faceCentroid(const int32_t faceIndex) const
{
  assert(_geomCtx != nullptr);
  const auto &facesStartIndices = _geomCtx->facesStartIndices();
  const auto start = facesStartIndices[faceIndex];
  const auto end = facesStartIndices[faceIndex + 1];
  const auto faceDegree = end - start;
  assert(faceDegree > 0);
  const auto* gindices = &_geomCtx->indices()[start];
  if (faceDegree == 3) {
    return _geomCtx->position(gindices[0]) + _geomCtx->position(gindices[1])
      + _geomCtx->position(gindices[2]);
  } else {
    return (_geomCtx->position(gindices[0])
            + _geomCtx->position(gindices[faceDegree / 4])
            + _geomCtx->position(gindices[faceDegree / 2])
            + _geomCtx->position(gindices[3 * faceDegree / 4]))
      * 3 / 4;
  }
}

int32_t
AttributeContext::predictionNeighborhoodInfo(
  const int32_t attrIndex, AttributePredictionInfo& pinfo) const
{
  assert(attrIndex >= 0 && attrIndex < vectorCount());
  const auto& vindices = _geomCtx->indices();
  const auto start = _cornerTable->adjacentCornersStartIndex(attrIndex);
  const auto end = _cornerTable->adjacentCornersEndIndex(attrIndex);
  const auto& adjacentCorners = _cornerTable->adjacentCorners();
  //  three neighbors predictors
  constexpr int32_t kMaxPredCount = 2;
  AttributeNeighborhoodInfo neighb3[kMaxPredCount];
  AttributeNeighborhoodInfo neighb2[kMaxPredCount];
  AttributeNeighborhoodInfo neighb1[kMaxPredCount];
  int32_t pcounter1 = 0;
  int32_t pcounter2 = 0;
  int32_t pcounter3 = 0;
  int32_t withinParaPredCount = 0;
  int32_t prevFaceIndex = -1;
  for (int32_t n = start; n < end; ++n) {
    const auto cornerIndex = adjacentCorners[n];
    const int32_t faceIndex = _cornerTable->faceIndex(cornerIndex);
    if (faceIndex == prevFaceIndex) {
      // Corners connected to the same face are always processed consecutively.
      // We ignore corners if they belong to a face we have alredy processed.
      continue;
    }
    prevFaceIndex = faceIndex;
    const auto vertexIndex = vindices[_cornerTable->index(cornerIndex)];

    // Local index of the predicted vertex on the processed face.
    const int32_t localIndex = _cornerTable->localFaceVertexIndex(cornerIndex);
    const int32_t faceDegree = _cornerTable->faceDegree(cornerIndex);

    // Computes local vertex index on the face from a provided offset from the
    // first vertex.
    auto computeLocalIndex = [faceDegree](int32_t offset) {
      if (offset < 0)
        return faceDegree + offset;
      if (offset >= faceDegree)
        return offset - faceDegree;
      return offset;
    };

    // Check neighborhood around the predicted vertex.
    // Each neighborhood is defined by a triplet of offsets from the `localIndex`.
    // E.g. 1 means counter-clocwise neighbor, 2 means skip counter-clowise neighbor, etc.
    // See image below where P is the predicted vertex corresponding to `attIndex`:
    //
    //            P
    //           / \
    //          /   \
    //         1    -1
    //         |     |
    //         2--- -2
    //
    //  - If two first neighbors are available, check the third neighbor, which corresponds
    //    to the within-face (within-parallelogram for quads) prediction neighborhood.
    //  - If the third neighbor is not available, try to use vertex on a neighboring face
    //    across the edge defined by the first two neighbors {-1, -2} or {2, 1}.
    for (auto neighbors : {Vec3<int>{-1, -2, 1}, Vec3<int>{2, 1, -1}}) {
      const int32_t attrLocalIndex0 = computeLocalIndex(localIndex + neighbors[0]);
      const int32_t attrLocalIndex1 = computeLocalIndex(localIndex + neighbors[1]);
      auto attrAcc0 = CornerTableFaceVertexAccessor(
        *_cornerTable, faceIndex, attrLocalIndex0);
      auto attrAcc1 = CornerTableFaceVertexAccessor(
        *_cornerTable, faceIndex, attrLocalIndex1);

      const auto attrIndex0 = attrAcc0.vertex();
      const auto attrIndex1 = attrAcc1.vertex();
      const auto t0 = attrIndex0 >= 0 && _status[attrIndex0];
      const auto t1 = attrIndex1 >= 0 && _status[attrIndex1];

      bool isWithinFace = false;

      if (t0 && t1) {
        const auto vertexIndex0 = vindices[attrAcc0.index()];
        const auto vertexIndex1 = vindices[attrAcc1.index()];

        int32_t attrIndex2 = -1;
        bool t2 = false;
        int32_t vertexIndex2 = -1;

        if (faceDegree > 3) {
          // Try to use third index on the same face if possible.
          int32_t attrLocalIndex2 = computeLocalIndex(localIndex + neighbors[2]);
          auto attrAcc2 = CornerTableFaceVertexAccessor(
            *_cornerTable, faceIndex, attrLocalIndex2);
          attrIndex2 = attrAcc2.vertex();
          t2 = attrIndex2 >= 0 && _status[attrIndex2];
          if (t2) {
            isWithinFace = true;
            vertexIndex2 = vindices[attrAcc2.index()];
          }
        }
        if (!t2) {
          // Try to get third index across face boundary.
          const int32_t leftCorner =
            _cornerTable->swingLeft(attrAcc0.leftMostCorner());
          int32_t oppositeFaceIndex = -1;
          if (leftCorner >= 0) {
            oppositeFaceIndex = _cornerTable->faceIndex(leftCorner);
          }
          if (oppositeFaceIndex != -1) {
            // If both faces are quads, we ignore triangulation and we always try to
            // select vertex that correspond to parallelogram with respect to the
            // predicted vertex (as opposed to selecting a mirror over the shared edge).
            // E.g. for the case below, we would choose {-1, -2, b} or {1, 2, d}.
            
            //  P ----  -1 ------ a
            //  |        |        |
            //  |        |   F0   |
            //  |        |        |
            //  1 -- (2 == -2)----b
            //  |        |
            //  |  F1    |
            //  |        |
            //  c ------ d
            
            if (faceDegree == 4 && _cornerTable->faceDegree(leftCorner) == 4) {
              // Left corner correspond to either vertices (-1) or (2) in the image
              // above. Get the local index of the vertex the neighboring faces F0 or F1
              // respectively.
              const int32_t leftLocalIndex =
                _cornerTable->localFaceVertexIndex(leftCorner);
              // Possible vertices we can use for prediction are (b, a) for F0 and
              // (c, d) for F1.
              int32_t oppCandidate0 = computeLocalIndex(leftLocalIndex + 2);
              int32_t oppCandidate1 = computeLocalIndex(leftLocalIndex + 3);
              if (neighbors[0] > 0) {
                // This corresponds to F1, in which case we want to select vertex `d` if
                // possible.
                std::swap(oppCandidate0, oppCandidate1);
              }
              auto attrAcc2_0 = CornerTableFaceVertexAccessor(
                *_cornerTable, oppositeFaceIndex, oppCandidate0);
              auto attrAcc2_1 = CornerTableFaceVertexAccessor(
                *_cornerTable, oppositeFaceIndex, oppCandidate1);

              const auto attrIndex2_0 = attrAcc2_0.vertex();
              const auto attrIndex2_1 = attrAcc2_1.vertex();
              const auto t2_0 = attrIndex2_0 >= 0 && _status[attrIndex2_0];
              const auto t2_1 = attrIndex2_1 >= 0 && _status[attrIndex2_1];
              if (t2_0) {
                // Our first choice is available, (either vertex `d` or `b`).
                attrIndex2 = attrIndex2_0;
                vertexIndex2 = vindices[attrAcc2_0.index()];
              } else if (t2_1) {
                // Use mirror prediction neighborhood if we can't use parallelogram.
                attrIndex2 = attrIndex2_1;
                vertexIndex2 = vindices[attrAcc2_1.index()];
              }
            } else {

              const auto oppCornerIndex = _cornerTable->previous(leftCorner);
              attrIndex2 = _cornerTable->vertex(oppCornerIndex);
              vertexIndex2 = vindices[_cornerTable->index(oppCornerIndex)];
            }
            t2 = attrIndex2 >= 0 && _status[attrIndex2];
          }
        }
        if (t2) {
          // We have three values available for prediction.
          if (
            withinParaPredCount < kMaxPredCount
            && _cornerTable->faceDegree(cornerIndex) == 4 && isWithinFace) {
            // Use withinParaPred to predict the texture coord. of the last vertex in a quad face.
            // If neighb3[pcounter3] has already been set before, it will be replaced here.
            auto& ninfo = neighb3[withinParaPredCount++];
            pcounter3 += ninfo.apred[2] < 0;
            if (neighbors[0] < 0) {
              ninfo.apred = Vec3<int32_t>(attrIndex2, attrIndex0, attrIndex1);
              ninfo.gpred =
                Vec3<int32_t>(vertexIndex2, vertexIndex0, vertexIndex1);
            } else {
              ninfo.apred = Vec3<int32_t>(attrIndex1, attrIndex2, attrIndex0);
              ninfo.gpred =
                Vec3<int32_t>(vertexIndex1, vertexIndex2, vertexIndex0);
            }
            ninfo.gindex = vertexIndex;
          } else if (pcounter3 < kMaxPredCount) {
            auto& ninfo = neighb3[pcounter3++];
            if (isWithinFace) {
              if (neighbors[0] < 0) {
                ninfo.apred = Vec3<int32_t>(attrIndex2, attrIndex0, attrIndex1);
                ninfo.gpred =
                  Vec3<int32_t>(vertexIndex2, vertexIndex0, vertexIndex1);
              } else {
                ninfo.apred = Vec3<int32_t>(attrIndex1, attrIndex2, attrIndex0);
                ninfo.gpred =
                  Vec3<int32_t>(vertexIndex1, vertexIndex2, vertexIndex0);
              }
            } else {
              ninfo.apred = Vec3<int32_t>(attrIndex1, attrIndex0, attrIndex2);
              ninfo.gpred =
                Vec3<int32_t>(vertexIndex1, vertexIndex0, vertexIndex2);
            }
            ninfo.gindex = vertexIndex;
          }
        }
        if (pcounter2 < kMaxPredCount && !pcounter3) {
          auto& ninfo = neighb2[pcounter2++];
          ninfo.apred = Vec3<int32_t>(attrIndex1, attrIndex0, -1);
          ninfo.gpred = Vec3<int32_t>(vertexIndex1, vertexIndex0, -1);
          ninfo.gindex = vertexIndex;
        }
      } else if (
        t0 && !t1 && pcounter1 < kMaxPredCount && !pcounter2 && !pcounter3) {
        const auto vertexIndex0 = vindices[attrAcc0.index()];
        auto& ninfo = neighb1[pcounter1++];
        ninfo.apred = Vec3<int32_t>(attrIndex0, -1, -1);
        ninfo.gpred = Vec3<int32_t>(vertexIndex0, -1, -1);
        ninfo.gindex = vertexIndex;
      } else if (
        !t0 && t1 && pcounter1 < kMaxPredCount && !pcounter2 && !pcounter3) {
        const auto vertexIndex1 = vindices[attrAcc1.index()];
        auto& ninfo = neighb1[pcounter1++];
        ninfo.apred = Vec3<int32_t>(attrIndex1, -1, -1);
        ninfo.gpred = Vec3<int32_t>(vertexIndex1, -1, -1);
        ninfo.gindex = vertexIndex;
      }
      if (faceDegree < 4 || (faceDegree == 4 && isWithinFace)) {
        // If the face degree is 3, we check only the first neighborhood because they are
        // all equal.
        // For quads, we terminate if we all face vertices were available for prediction
        // (within parallelogram prediction).
        break;
      }
    }
  }
  auto& neighbs = pinfo.neighbs;
  if (pcounter3 > 0) {
    neighbs[0] = neighb3[0];
    neighbs[1] = neighb3[1];
  } else if (pcounter2 > 0) {
    neighbs[0] = neighb2[0];
    neighbs[1] = neighb2[1];
  } else {
    neighbs[0] = neighb1[0];
    neighbs[1] = neighb1[1];
  }

  return withinParaPredCount;
}

}  // namespace pmc
