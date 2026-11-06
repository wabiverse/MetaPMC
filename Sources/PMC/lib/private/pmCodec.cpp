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

#include <lib/private/pmCodecPrivate.hpp>
#include <lib/private/pmMath.hpp>
#include <lib/private/xtd/bit.hpp>
#include <lib/public/pmc/pmCodec.hpp>

namespace pmc {

template<typename T>
T applysign(const T &a, const T& b) {
  return b < 0 ? -a : a;
}

void
computeGeneralizedParallelogramPrediction(
  const int32_t* const A,
  const int32_t* const B,
  const int32_t* const C,
  const int32_t len,
  const GVec& pa,
  const GVec& pb,
  const GVec& pc,
  const GVec& pd,
  int32_t* const predictor)
{
  const auto ca = pa - pc;
  const auto cb = pb - pc;
  const auto cd = pd - pc;
  auto a2 = norm2<int64_t>(ca);
  auto b2 = norm2<int64_t>(cb);

  auto ab = dot<int64_t>(ca, cb);
  auto ad = dot<int64_t>(ca, cd);
  auto bd = dot<int64_t>(cb, cd);

  const auto n = std::max<int>(0, xtd::bit_width(uint64_t(a2 | b2 | std::abs(ad) | std::abs(bd))) - 15);
  // make a2, b2 unsigned 15-bit integers
  a2 >>= n;
  b2 >>= n;

  // make ab, ad, bd signed 16-bit integers
  ab = applysign(std::abs(ab) >> n, ab);
  ad = applysign(std::abs(ad) >> n, ad);
  bd = applysign(std::abs(bd) >> n, bd);

  // det is unsigned 30-bit integer
  auto det = std::max<int64_t>(a2 * b2 - ab * ab, 0);

  auto alpha = det == 0 ? 0 : b2 * ad - ab * bd - det;
  auto beta = det == 0 ? 0 : a2 * bd - ab * ad - det;

  constexpr ApproximateDivider div;
  constexpr auto limit = ipower2minus1(div.kLgOne + 8);
  // add 1 to avoid division by 0
  const auto w1 = det == 0 ? 0 : applysign(std::min(div(std::abs(alpha), det), limit), alpha);
  const auto w2 = det == 0 ? 0 : applysign(std::min(div(std::abs(beta), det), limit), beta);

  for (int32_t k = 0; k < len; ++k) {
    auto p = w1 * (A[k] - C[k]) + w2 * (B[k] - C[k]);
    p = divExp2RoundHalfInf(p, div.kLgOne) + A[k] + (B[k] - C[k]);
    predictor[k] = int32_t(p);
  }
}

template<ApproximateDivider div>
static std::pair<int64_t, int64_t>
computeTexCoordinatesWeights(const GVec& pa, const GVec& pb, const GVec& pd)
{
  auto ab2 = norm2<int64_t>(pb - pa);
  auto ad2 = norm2<int64_t>(pd - pa);
  auto bd2 = norm2<int64_t>(pd - pb);

  const auto n = std::max<int>(0, xtd::bit_width(uint64_t(ab2 | ad2 | bd2)) - 15);

  ab2 >>= n;
  ad2 >>= n;
  bd2 >>= n;

  if (ab2 == 0) {
    return std::make_pair(ipower2(div.kLgOne - 1), ipower2(div.kLgOne - 1));
  }

  auto x = ab2 + ad2 - bd2;
  // Note: std::max needed as value can be below 0 because of precision reduction above
  const auto delta = std::max<int64_t>(ad2 * ab2 * 4 - x * x, 0);
  auto y = int64_t(approximateSqrt(delta));

  constexpr auto limit = ipower2minus1(div.kLgOne + 8);
  x = applysign(std::min(div(std::abs(x), 2 * ab2 + 1), limit), x);
  y = applysign(std::min(div(std::abs(y), 2 * ab2 + 1), limit), y);

  return std::make_pair(x, y);
}

void
computeTexCoordinatesPrediction(
  const int32_t* const A,
  const int32_t* const B,
  const GVec& pa,
  const GVec& pb,
  const GVec& pd,
  int32_t* const predictor1,
  int32_t* const predictor2)
{
  constexpr ApproximateDivider div;

  auto [x, y] = computeTexCoordinatesWeights<div>(pa, pb, pd);

  const int64_t AB[2] = {B[0] - A[0], B[1] - A[1]};
  auto p0 = A[0] + divExp2RoundHalfInf(x * AB[0] + y * AB[1], div.kLgOne);
  auto p1 = A[1] + divExp2RoundHalfInf(x * AB[1] - y * AB[0], div.kLgOne);
  constexpr auto MaxPredictorValue = ipower2minus1(30);
  predictor1[0] = int32_t(clamp(p0, -MaxPredictorValue, MaxPredictorValue));
  predictor1[1] = int32_t(clamp(p1, -MaxPredictorValue, MaxPredictorValue));
  y = -y;
  p0 = A[0] + divExp2RoundHalfInf(x * AB[0] + y * AB[1], div.kLgOne);
  p1 = A[1] + divExp2RoundHalfInf(x * AB[1] - y * AB[0], div.kLgOne);
  predictor2[0] = int32_t(clamp(p0, -MaxPredictorValue, MaxPredictorValue));
  predictor2[1] = int32_t(clamp(p1, -MaxPredictorValue, MaxPredictorValue));
}

void
computeTexCoordinatesPrediction(
  const int32_t* const A,
  const int32_t* const B,
  const int32_t* const C,
  const GVec& pa,
  const GVec& pb,
  const GVec& pd,
  int32_t* const predictor)
{
  constexpr ApproximateDivider div;

  auto [x, y] = computeTexCoordinatesWeights<div>(pa, pb, pd);

  const int64_t AB[2] = {B[0] - A[0], B[1] - A[1]};
  const int64_t CA[2] = {A[0] - C[0], A[1] - C[1]};

  if (CA[1] * AB[0] >= CA[0] * AB[1]) {
    y = -y;
  }

  auto p0 = A[0] + divExp2RoundHalfInf(x * AB[0] + y * AB[1], div.kLgOne);
  auto p1 = A[1] + divExp2RoundHalfInf(x * AB[1] - y * AB[0], div.kLgOne);
  constexpr auto MaxPredictorValue = ipower2minus1(30);
  predictor[0] = int32_t(clamp(p0, -MaxPredictorValue, MaxPredictorValue));
  predictor[1] = int32_t(clamp(p1, -MaxPredictorValue, MaxPredictorValue));
}

int32_t
computeApproximateDiamondAngle(
  const int64_t u0, const int64_t u1, const int64_t u2,
  const int64_t v0, const int64_t v1, const int64_t v2)
{
  const auto x = u0 * v0 + u1 * v1 + u2 * v2;
  const auto a = std::abs(u1 * v2 - u2 * v1);
  const auto b = std::abs(u2 * v0 - u0 * v2);
  const auto c = std::abs(u0 * v1 - u1 * v0);
  const auto m = std::max(std::max(a, b), c);
  const auto y = 3 * m + a + b + c;
  const auto num = 4 * std::abs(x);
  const int sx = (x >> 63);
  const uint64_t denom = num + y;

  constexpr ApproximateDivider div;
  return int32_t(16 - (divExp2RoundHalfInf(div(num, denom), div.kLgOne - 4) ^ sx) + sx);
}

int32_t
computeApproximateDiamondAngle(const Vec3<int32_t>& u, const Vec3<int32_t>& v)
{
  return computeApproximateDiamondAngle(u[0], u[1], u[2], v[0], v[1], v[2]);
}

void
computeInverseAlignedOctahedronTransform(
  ASubVec& normal, const ASubVec& predictor, const int32_t oneOcs)
{
  assert(std::abs(normal[0]) <= oneOcs);
  assert(std::abs(normal[1]) <= oneOcs);
  const auto s = normal[0];
  const auto t = normal[1];
  const auto as = std::abs(s);
  const auto at = std::abs(t);
  int32_t nz = oneOcs - as - at;
  int32_t nx, ny;
  if (nz >= 0) {
    nx = s;
    ny = t;
  } else {
    if (s >= 0) {
      nx = oneOcs - at;
    } else {
      nx = at - oneOcs;
    }
    if (t >= 0) {
      ny = oneOcs - as;
    } else {
      ny = as - oneOcs;
    }
  }
  const auto apx = std::abs(predictor[0]);
  const auto apy = std::abs(predictor[1]);
  const auto apz = std::abs(predictor[2]);
  if (apx >= apy && apx >= apz) {
    normal[0] = predictor[0] >= 0 ? nz : -nz;
    normal[1] = ny;
    normal[2] = nx;
  } else if (apy >= apz) {
    normal[0] = nx;
    normal[1] = predictor[1] >= 0 ? nz : -nz;
    normal[2] = ny;
  } else {
    normal[0] = nx;
    normal[1] = ny;
    normal[2] = predictor[2] >= 0 ? nz : -nz;
  }
}

void
computeInverseAlignedOctahedronTransform(
  ASubVec& normal,
  const ASubVec& predictor,
  const AVec&,
  const int32_t oneOcs)
{
  int32_t flip = 0;
  const int32_t mod = 2 * oneOcs + 1;
  auto s = normal[0];
  while (s > oneOcs) {
    s -= mod;
    flip ^= 1;
  }
  while (s < -oneOcs) {
    s += mod;
    flip ^= 1;
  }
  auto t = normal[1];
  while (t > oneOcs) {
    t -= mod;
    flip ^= 1;
  }
  while (t < -oneOcs) {
    t += mod;
    flip ^= 1;
  }
  if (flip) {
    s = -s;
    t = -t;
  }
  const auto as = std::abs(s);
  const auto at = std::abs(t);
  assert(as <= oneOcs);
  assert(at <= oneOcs);
  int32_t nz = oneOcs - as - at;
  int32_t nx, ny;
  if (nz >= 0) {
    nx = s;
    ny = t;
  } else {
    if (s >= 0) {
      nx = oneOcs - at;
    } else {
      nx = at - oneOcs;
    }
    if (t >= 0) {
      ny = oneOcs - as;
    } else {
      ny = as - oneOcs;
    }
  }
  const auto apx = std::abs(predictor[0]);
  const auto apy = std::abs(predictor[1]);
  const auto apz = std::abs(predictor[2]);
  if (apx >= apy && apx >= apz) {
    normal[0] = predictor[0] >= 0 ? nz : -nz;
    normal[1] = ny;
    normal[2] = nx;
  } else if (apy >= apz) {
    normal[0] = nx;
    normal[1] = predictor[1] >= 0 ? nz : -nz;
    normal[2] = ny;
  } else {
    normal[0] = nx;
    normal[1] = ny;
    normal[2] = predictor[2] >= 0 ? nz : -nz;
  }
}

void
computeAlignedOctahedronTransform(
  ASubVec& normal, ASubVec& predictor, const int32_t oneOcs)
{
  const auto nx = normal[0];
  const auto ny = normal[1];
  const auto nz = normal[2];
  const auto px = predictor[0];
  const auto py = predictor[1];
  const auto pz = predictor[2];
  const auto apx = std::abs(px);
  const auto apy = std::abs(py);
  const auto apz = std::abs(pz);
  if (apx >= apy && apx >= apz) {
    normal[0] = nz;
    normal[2] = nx;
    predictor[0] = pz;
    predictor[2] = px;
  } else if (apy >= apz) {
    normal[1] = nz;
    normal[2] = ny;
    predictor[1] = pz;
    predictor[2] = py;
  }
  if (predictor[2] < 0) {
    normal[2] = -normal[2];
  }

  if (normal[2] < 0) {
    int32_t s, t;
    if (normal[0] >= 0) {
      s = oneOcs - std::abs(normal[1]);
    } else {
      s = std::abs(normal[1]) - oneOcs;
    }
    if (normal[1] >= 0) {
      t = oneOcs - std::abs(normal[0]);
    } else {
      t = std::abs(normal[0]) - oneOcs;
    }
    normal[0] = s;
    normal[1] = t;
  }
}

const ASubVec
computeAlignedOctahedronTransformWithRef(
  const int32_t* normal,
  const ASubVec& ref,
  const int32_t oneOcs)
{
  const auto nx = normal[0];
  const auto ny = normal[1];
  const auto nz = normal[2];
  const auto px = ref[0];
  const auto py = ref[1];
  auto pz = ref[2];
  const auto apx = std::abs(px);
  const auto apy = std::abs(py);
  const auto apz = std::abs(pz);

  ASubVec result;

  if (apx >= apy && apx >= apz) {
    result[0] = nz;
    result[1] = ny;
    result[2] = nx;
    pz = px;
  } else if (apy >= apz) {
    result[0] = nx;
    result[1] = nz;
    result[2] = ny;
    pz = py;
  } else {
    result[0] = nx;
    result[1] = ny;
    result[2] = nz;
  }
  if (pz < 0) {
    result[2] = -result[2];
  }

  if (result[2] < 0) {
    int32_t s, t;
    if (result[0] >= 0) {
      s = oneOcs - std::abs(result[1]);
    } else {
      s = std::abs(result[1]) - oneOcs;
    }
    if (result[1] >= 0) {
      t = oneOcs - std::abs(result[0]);
    } else {
      t = std::abs(result[0]) - oneOcs;
    }
    result[0] = s;
    result[1] = t;
  }

  return result;
}

ASubVec
computeAlignedOctahedronTransform(ASubVec predictor)
{
  const auto px = predictor[0];
  const auto py = predictor[1];
  const auto pz = predictor[2];
  const auto apx = std::abs(px);
  const auto apy = std::abs(py);
  const auto apz = std::abs(pz);
  if (apx >= apy && apx >= apz) {
    predictor[0] = pz;
    predictor[2] = px;
  } else if (apy >= apz) {
    predictor[1] = pz;
    predictor[2] = py;
  }
  if (predictor[2] < 0) {
    predictor[2] = -predictor[2];
  }
  assert(
    std::abs(predictor[0]) <= predictor[2]
    && std::abs(predictor[1]) <= predictor[2]);
  assert(predictor[2] >= 0);
  return predictor;
}

Error
estimateQuantizedCornerNormals(
  const std::vector<GVec>& points,
  const std::vector<int32_t>& facesStartIndexes,
  const std::vector<int32_t>& vindices,
  const std::vector<int32_t>& nindices,
  const int32_t normalCount,
  const bool isVertexAttributeWithExplicitIndices,
  std::vector<NVec>& pnormals,
  const int32_t oneOcs,
  const bool octahedral)
{
  const auto vertexCount = int32_t(points.size());
  UNUSED(vertexCount);
  const auto faceCount = int32_t(facesStartIndexes.size()) - 1;
  std::vector<Vec3<int64_t>> tnormals(normalCount, int64_t(0));
  for (int32_t f = 0; f < faceCount; ++f) {
    const auto i0 = facesStartIndexes[f];
    const auto i1 = facesStartIndexes[f + 1] - 1;
    for (int32_t i = i0 + 1; i < i1; ++i) {
      const Triangle cornerIndices(i0, i, i + 1);
      const Triangle vtri(vindices[cornerIndices[0]],
                          vindices[cornerIndices[1]],
                          vindices[cornerIndices[2]]);
      assert(vtri[0] >= 0 && vtri[0] < vertexCount);
      assert(vtri[1] >= 0 && vtri[1] < vertexCount);
      assert(vtri[2] >= 0 && vtri[2] < vertexCount);
      const auto& p0 = points[vtri[0]];
      const auto& p1 = points[vtri[1]];
      const auto& p2 = points[vtri[2]];
      const auto tnormal = cross<int64_t>(p1 - p0, p2 - p0);
      for (int32_t k = 0; k < 3; ++k) {
        const auto nindex = isVertexAttributeWithExplicitIndices
            ? nindices[vtri[k]]
            : nindices[cornerIndices[k]];
        assert(nindex >= 0 && nindex < normalCount);
        tnormals[nindex] += tnormal;
      }
    }
  }

  constexpr int32_t MaxValueLog2 = 14;
  pnormals.resize(normalCount);
  for (int32_t i = 0; i < normalCount; ++i) {
    auto& tnormal = tnormals[i];
    if (!octahedral) {
      const auto n = xtd::bit_width(1 + normInf<uint64_t>(tnormal));
      if (n > MaxValueLog2) {
        tnormal = divExp2RoundHalfInf(tnormal, n - MaxValueLog2);
      }
    }
    auto& pnormal = pnormals[i];
    const auto norm =
      octahedral ? norm1<uint64_t>(tnormal) : norm2<uint64_t>(tnormal);
    if (norm == 0) {
      pnormal = NVec(0, 0, oneOcs);
    } else if (octahedral) {
      const auto n = xtd::bit_width(norm);
      const int32_t s = n - (MaxValueLog2 + 1);
      const int32_t sp = std::max(s, 0);
      const int32_t sm = std::max(-s, 0);
      const auto norm15 = s > 0 ? norm >> sp : norm << sm;
      assert(norm15 >= 16384 && norm15 < 32768);
      auto inv = [&](int32_t n) {
        return ((1 << 30) + n /2 ) / n;
      };
      const auto lo = norm15 & 0x7f00;
      const auto hi = lo + 0x100;
      const auto frac = norm15 & 0xff;
      const auto d = ((inv(lo) - (((inv(lo) - inv(hi)) * frac + 128) >> 8)) * oneOcs + 16384) >> 15;
      int32_t sum = 0;
      int32_t l = 0;
      int32_t m = 0;
      for (int32_t k = 0; k < 3; ++k) {
        pnormal[k] = std::copysign(
          ((s > 0 ? std::abs(tnormal[k]) >> sp : std::abs(tnormal[k]) << sm)
             * d
           + (1 << 14))
            >> 15,
          tnormal[k]);
        const auto a = std::abs(pnormal[k]);
        sum += a;
        if (a > m) {
          m = a;
          l = k;
        }
      }

      int32_t delta = oneOcs - sum;

      sum -= std::abs(pnormal[l]);
      pnormal[l] = std::copysign(m + delta, tnormal[l]);
      sum += std::abs(pnormal[l]);
      assert(sum == oneOcs);
    } else {
      const auto d = oneOcs * approximateISqrt(norm);
      for (int32_t k = 0; k < 3; ++k) {
        pnormal[k] = int32_t(divExp2RoundHalfInf(tnormal[k] * d, 30));
      }
    }
  }

  return Error::OK;
}

Error
checkGeometryMeshpartBuffers(
  const GeometryMeshpartBuffers& buffers,
  const size_t vertexCount,
  const size_t faceCount,
  const size_t indexCount)
{
  const auto& geomPositions = buffers.positions;
  if (geomPositions.data == nullptr) {
    return Error::GEOMETRY_MESHPART_INVALID_POSITIONS_BUFFER;
  }

  if (geomPositions.vectorCount < vertexCount) {
    return Error::GEOMETRY_MESHPART_POSITION_BUFFER_OVERFLOW;
  }

  if (geomPositions.componentsPerVector != 3) {
    return Error::GEOMETRY_MESHPART_UNEXPECTED_POSITION_COMPONENTS_COUNT;
  }

  const auto& geomIndices = buffers.indices;
  if (geomIndices.data == nullptr) {
    return Error::GEOMETRY_MESHPART_INVALID_INDICES_BUFFER;
  }

  if (geomIndices.vectorCount < indexCount) {
    return Error::GEOMETRY_MESHPART_INDEX_BUFFER_OVERFLOW;
  }

  const auto& geomFaceDegrees = buffers.faceDegrees;
  if (geomFaceDegrees.data == nullptr) {
    return Error::GEOMETRY_MESHPART_INVALID_FACE_INDEX_COUNTS_BUFFER;
  }

  if (geomFaceDegrees.vectorCount < faceCount) {
    return Error::GEOMETRY_MESHPART_FACE_VERTEX_COUNTS_BUFFER_OVERFLOW;
  }

  return Error::OK;
}

Error
checkGeometryMeshpart(const GeometryMeshpart& geometryMeshpart)
{
  const auto& info = geometryMeshpart.info;
  return checkGeometryMeshpartBuffers(
    geometryMeshpart.buffers, info.vertexCount, info.faceCount, info.indexCount);
}

Error
checkAttributeMeshpartBuffers(
  const AttributeMeshpartBuffers& buffers,
  const size_t vectorCount,
  const size_t componentsPerVector,
  const size_t indexCount)
{
  const auto& attrValues = buffers.values;
  if (vectorCount && attrValues.data == nullptr) {
    return Error::ATTRIBUTE_MESHPART_INVALID_VALUES_BUFFER;
  }

  if (attrValues.vectorCount < vectorCount) {
    return Error::ATTRIBUTE_MESHPART_VALUES_BUFFER_OVERFLOW;
  }

  if (attrValues.componentsPerVector != componentsPerVector) {
    return Error::ATTRIBUTE_MESHPART_UNEXPECTED_VALUES_COMPONENTS_COUNT;
  }

  if (indexCount) {
    const auto& attrIndices = buffers.indices;
    if (attrIndices.data == nullptr) {
      return Error::ATTRIBUTE_MESHPART_INVALID_INDICES_BUFFER;
    }

    if (attrIndices.vectorCount < indexCount) {
      return Error::ATTRIBUTE_MESHPART_INDEX_BUFFER_OVERFLOW;
    }
  }

  return Error::OK;
}

Error
checkAttributeMeshpart(const AttributeMeshpart& attributeMeshpart)
{
  const auto& info = attributeMeshpart.info;
  const auto vectorCount = info.deduplicatedValues ? info.indexCount : info.vectorCount;
  const auto indexCount = info.explicitIndices ? info.indexCount : 0;
  return checkAttributeMeshpartBuffers(
      attributeMeshpart.buffers, vectorCount,
      info.componentsPerVector, indexCount);
}

}  // namespace pmc
