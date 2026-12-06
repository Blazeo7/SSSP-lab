#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>

namespace sp {

// k bounds the base case and the per-call budget; t sets how coarsely each level splits its work.
struct DuanParameters {
  int k;
  int t;

  // k = floor(log^(1/3) n), t = floor(log^(2/3) n), both at least 1.
  static DuanParameters forVertexCount(int vertex_count) {
    const double log_n = vertex_count > 1 ? std::log2(static_cast<double>(vertex_count)) : 0.0;
    return {std::max(1, static_cast<int>(std::floor(std::cbrt(log_n)))),
            std::max(1, static_cast<int>(std::floor(std::pow(log_n, 2.0 / 3.0))))};
  }
};

namespace duan_detail {

// 2^exponent, saturated so that budgets of huge levels cannot overflow.
inline std::size_t pow2(long long exponent) {
  constexpr int kMaxShift = std::numeric_limits<std::size_t>::digits - 2;
  return std::size_t{1} << std::clamp<long long>(exponent, 0, kMaxShift);
}

// Top level L = ceil(ceil(log2 n) / t), so that 2^(L * t) >= n.
inline int levelsFor(int vertex_count, int t) {
  const int log_n = std::bit_width(static_cast<unsigned>(std::max(vertex_count, 1) - 1));
  return (log_n + t - 1) / t;
}

// A call at `level` pulls batches of M = 2^((level - 1) * t) vertices.
inline std::size_t batchSize(int level, int t) {
  return pow2(static_cast<long long>(level - 1) * t);
}

// A call at `level` stops after completing k * 2^(level * t) vertices.
inline std::size_t budget(int level, DuanParameters parameters) {
  const std::size_t scale = pow2(static_cast<long long>(level) * parameters.t);
  const auto k = static_cast<std::size_t>(parameters.k);
  constexpr std::size_t kMax = std::numeric_limits<std::size_t>::max();
  return scale > kMax / k ? kMax : scale * k;
}

}  // namespace duan_detail

}  // namespace sp
