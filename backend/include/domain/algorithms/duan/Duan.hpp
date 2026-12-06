#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "domain/algorithms/IAlgorithm.hpp"
#include "domain/graph/Graph.hpp"
#include "domain/priority_queue/PriorityQueueConcept.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace sp {

// k bounds the base case and the per-call budget; t sets how coarsely each level splits its work.
struct DuanParameters {
  int k;
  int t;

  // k = floor(log^(1/3) n), t = floor(log^(2/3) n), both at least 1.
  static DuanParameters forVertexCount(int vertex_count);
};

// Duan et al. (arXiv 2504.17033): recursive bounded multi-source shortest paths (BMSSP).
// Current increment: FindPivots shrinks each call's frontier; D is a plain priority queue `Q`.
//
// Ties: the paper assumes distinct path lengths. Here, batches never split a group of equal keys,
// so every returned vertex is strictly below the returned bound.
template <PriorityQueue Q>
class Duan : public IAlgorithm {
 public:
  static_assert(std::same_as<typename Q::Value, QueueEntry>,
                "Duan requires a priority queue whose value type is QueueEntry");

  static constexpr double INF = std::numeric_limits<double>::infinity();

  // The graph is only read, so several instances (e.g. parallel benchmark threads) can share it.
  Duan(std::shared_ptr<const Graph> graph, Q queue, int source);
  Duan(std::shared_ptr<const Graph> graph, Q queue, int source, DuanParameters parameters);
  Duan(Graph graph, Q queue, int source);

  // There is no step trace yet: step() runs the whole algorithm once.
  bool step();
  void run();
  void runFast();

  [[nodiscard]] const std::vector<double>& distances() const noexcept;
  [[nodiscard]] const std::vector<int>& predecessors() const noexcept;
  [[nodiscard]] DuanParameters parameters() const noexcept;
  [[nodiscard]] int levels() const noexcept;
  [[nodiscard]] bool finished() const noexcept;

 private:
  std::shared_ptr<const Graph> graph_;

  int source_;
  DuanParameters parameters_;
  int levels_;

  std::vector<double> distances_;
  std::vector<int> predecessors_;

  // At most one call per level is active at a time, so each level owns one queue (D) and its
  // handles. Level 0 is the base case's heap.
  std::vector<Q> queues_;
  std::vector<std::vector<std::optional<typename Q::Handle>>> handles_;
  // Vertices pushed into a level's queue, so its handles are reset in O(touched), not O(n).
  std::vector<std::vector<int>> touched_;

  // Per level: the batch pulled from D (the sources of the call one level down), K, and the set W
  // that FindPivots reached (added to U at the end of the call).
  std::vector<std::vector<int>> batches_;
  std::vector<std::vector<int>> prepends_;
  std::vector<std::vector<int>> reached_;

  // FindPivots scratch. It runs to completion before any recursion, so one set is enough.
  std::vector<int> pivots_;
  std::vector<int> round_previous_;
  std::vector<int> round_current_;
  std::vector<int> stack_;

  // Each call appends the vertices it completes (U); a caller's U_i is the range after its mark.
  std::vector<int> completed_;
  std::vector<bool> complete_;

  // Set membership by epoch: `marks[v] == epoch` means "v is in the set", and a new epoch empties
  // the set in O(1). `in_reached_` is W during FindPivots; `marks_` serves short-lived sets (one
  // Bellman-Ford round, one pivot search, one base case, one call's U).
  std::vector<std::uint64_t> in_reached_;
  std::vector<std::uint64_t> marks_;
  std::uint64_t epoch_{0};

  bool finished_{false};

  void reset();

  double bmssp(int level, double bound, std::span<const int> sources);
  void findPivots(int level, double bound, std::span<const int> sources);
  double baseCase(double bound, std::span<const int> sources);
  double pull(int level, std::size_t count, double bound);

  void insert(int level, int vertex, double key);
  void complete(int vertex);
  void dropCompleted(int level);
  void clearLevel(int level);

  [[nodiscard]] std::size_t budget(int level) const noexcept;
};

}  // namespace sp

#define DUAN_TPP
#include "domain/algorithms/duan/Duan.tpp"
#undef DUAN_TPP
