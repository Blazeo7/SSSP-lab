#pragma once

#include <concepts>
#include <limits>
#include <map>
#include <memory>
#include <vector>

#include "domain/algorithms/IAlgorithm.hpp"
#include "domain/algorithms/duan/DuanParameters.hpp"
#include "domain/commands/CommandSink.hpp"
#include "domain/commands/DuanCommand.hpp"
#include "domain/graph/Graph.hpp"
#include "domain/priority_queue/PriorityQueueConcept.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace sp {

// Duan et al. (arXiv 2504.17033) written for reading and visualization, not for speed: plain
// recursion, local containers, and one DuanCommand for every step. It follows the paper's
// Algorithms 1-3 and makes the same choices as the fast `Duan<Q>` (equal keys are never split
// across a batch, completed vertices are dropped from pulled batches), so both compute the same
// distances. D is a map from vertex to key; `Q` is the heap of the base-case Dijkstra.
//
// There is no resumable state machine: run() executes the whole algorithm and the trace is
// replayed by the client (see backend/architecture.md). step() therefore runs it once.
template <PriorityQueue Q, typename Sink = NullCommandSink>
class SteppedDuan : public IAlgorithm {
 public:
  static_assert(std::same_as<typename Q::Value, QueueEntry>,
                "SteppedDuan requires a priority queue whose value type is QueueEntry");

  static constexpr double INF = std::numeric_limits<double>::infinity();

  SteppedDuan(std::shared_ptr<const Graph> graph, Q queue, Sink sink, int source);
  SteppedDuan(std::shared_ptr<const Graph> graph,
              Q queue,
              Sink sink,
              int source,
              DuanParameters parameters);

  bool step();
  void run();
  void runFast();

  [[nodiscard]] const std::vector<double>& distances() const noexcept;
  [[nodiscard]] const std::vector<int>& predecessors() const noexcept;
  [[nodiscard]] DuanParameters parameters() const noexcept;
  [[nodiscard]] int levels() const noexcept;
  [[nodiscard]] bool finished() const noexcept;

 private:
  // D of one call: vertex -> smallest key it was given.
  using Frontier = std::map<int, double>;

  struct CallResult {
    double bound;                // B': everything below it that the call is responsible for is done
    std::vector<int> completed;  // U
  };

  struct Batch {
    std::vector<int> vertices;  // S_i
    double bound;               // B_i: every key left in D is >= it
  };

  struct Pivots {
    std::vector<int> pivots;   // P
    std::vector<int> reached;  // W
  };

  std::shared_ptr<const Graph> graph_;
  Q base_queue_;
  Sink sink_;
  int source_;
  DuanParameters parameters_;
  int levels_;

  std::vector<double> distances_;
  std::vector<int> predecessors_;
  std::vector<bool> complete_;
  bool finished_{false};

  void emit(DuanCommand command);

  CallResult bmssp(int level, double bound, const std::vector<int>& sources);
  Pivots findPivots(int level, double bound, const std::vector<int>& sources);
  CallResult baseCase(double bound, const std::vector<int>& sources);

  void insert(int level, Frontier& frontier, int vertex, double key);
  void batchPrepend(int level, Frontier& frontier, const std::vector<int>& vertices);
  Batch pull(int level, Frontier& frontier, std::size_t count, double bound);

  void lower(int level, int from, const Edge& edge, double candidate);
  void complete(int vertex);
};

}  // namespace sp

#define STEPPED_DUAN_TPP
#include "domain/algorithms/duan/SteppedDuan.tpp"
#undef STEPPED_DUAN_TPP
