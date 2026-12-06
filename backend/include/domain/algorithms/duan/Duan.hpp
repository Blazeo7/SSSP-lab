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
#include "domain/priority_queue/BatchQueue.hpp"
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
// Each level's D is a BatchQueue (Lemma 3.3). `Q` is only the heap of the base-case Dijkstra.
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

  // Everything the relaxation loops read or write per vertex, in one 32-byte record, so touching a
  // vertex costs one cache miss instead of one per array. `mark == epoch` means "v is in the set"
  // and a new epoch empties the set in O(1): `reached` is W during FindPivots, `other` serves
  // short-lived sets (one Bellman-Ford round, one pivot search, one base case).
  struct alignas(32) Vertex {
    double distance{INF};
    int predecessor{-1};
    std::uint64_t reached{0};
    std::uint64_t other{0};
  };
  std::vector<Vertex> vertices_;
  std::uint64_t epoch_{0};

  // The result, copied out of `vertices_` when a run ends (IAlgorithm returns vectors).
  std::vector<double> distances_;
  std::vector<int> predecessors_;

  // At most one call per level is active at a time, so each level >= 1 owns one D, at index
  // level - 1.
  std::vector<BatchQueue> batch_queues_;

  // The base case's heap and handles. Pushed vertices are listed so that the handles are reset in
  // O(touched), not O(n).
  Q base_queue_;
  std::vector<std::optional<typename Q::Handle>> base_handles_;
  std::vector<int> base_touched_;

  // Per level: the batch pulled from D (the sources of the call one level down), K, and the set W
  // that FindPivots reached (added to U at the end of the call).
  std::vector<std::vector<int>> batches_;
  std::vector<std::vector<int>> prepends_;
  std::vector<BatchQueue::Entry> prepend_entries_;
  std::vector<std::vector<int>> reached_;

  // FindPivots scratch. It runs to completion before any recursion, so one set is enough.
  std::vector<int> pivots_;
  std::vector<int> round_previous_;
  std::vector<int> round_current_;
  std::vector<int> stack_;

  // Each call appends the vertices it completes (U); a caller's U_i is the range after its mark.
  std::vector<int> completed_;
  // One bit per vertex, so it stays in cache.
  std::vector<bool> complete_;

  bool finished_{false};

  void reset();

  double bmssp(int level, double bound, std::span<const int> sources);
  void findPivots(int level, double bound, std::span<const int> sources);
  double baseCase(double bound, std::span<const int> sources);

  void baseInsert(int vertex, double key);
  void complete(int vertex);

  [[nodiscard]] std::size_t budget(int level) const noexcept;
};

}  // namespace sp

#define DUAN_TPP
#include "domain/algorithms/duan/Duan.tpp"
#undef DUAN_TPP
