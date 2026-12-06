#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "domain/algorithms/IAlgorithm.hpp"
#include "domain/commands/CommandSink.hpp"
#include "domain/commands/DijkstraCommand.hpp"
#include "domain/graph/Graph.hpp"
#include "domain/priority_queue/PriorityQueueConcept.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace sp {

enum class DijkstraPhase { Initialize, ExtractMin, ExamineEdge, RelaxEdge, Finished };

template <PriorityQueue Q, typename Sink = NullCommandSink>
class Dijkstra : public IAlgorithm {
 public:
  static_assert(std::same_as<typename Q::Value, QueueEntry>,
                "Dijkstra requires a priority queue whose value type is QueueEntry");

  static constexpr double INF = std::numeric_limits<double>::infinity();

  // The graph is only read, so several instances (e.g. parallel benchmark threads) can share it.
  Dijkstra(std::shared_ptr<const Graph> graph, Q queue, Sink sink, int source);
  Dijkstra(Graph graph, Q queue, Sink sink, int source);

  bool step();
  void run();
  void runFast();

  [[nodiscard]] const std::vector<double>& distances() const noexcept;
  [[nodiscard]] const std::vector<int>& predecessors() const noexcept;
  [[nodiscard]] const std::vector<bool>& settled() const noexcept;
  [[nodiscard]] DijkstraPhase phase() const noexcept;
  [[nodiscard]] int currentVertex() const noexcept;
  [[nodiscard]] std::size_t currentEdgeIndex() const noexcept;
  [[nodiscard]] bool finished() const noexcept;

 private:
  std::shared_ptr<const Graph> graph_;
  Q queue_;
  Sink sink_;

  int source_;

  std::vector<double> distances_;
  std::vector<int> predecessors_;
  std::vector<bool> settled_;

  std::vector<std::optional<typename Q::Handle>> handles_;

  DijkstraPhase phase_{DijkstraPhase::Initialize};
  int current_vertex_{-1};

  std::span<const Edge> current_neighbors_;
  Edge current_edge_{-1, 0.0};
  std::size_t edge_index_{0};

  void emit(const DijkstraCommand& command);

  void reset();
  void initializeSource();
  void extractMin();
  void relaxCurrentEdge();
  void relax(int u, const Edge& edge);
  void finish();
};

}  // namespace sp

#define DIJKSTRA_TPP
#include "domain/algorithms/dijkstra/Dijkstra.tpp"
#undef DIJKSTRA_TPP
