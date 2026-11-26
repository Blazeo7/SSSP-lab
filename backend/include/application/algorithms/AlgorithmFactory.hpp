#pragma once

#include <memory>
#include <vector>

#include "application/algorithms/AlgorithmConfig.hpp"
#include "domain/algorithms/IAlgorithm.hpp"
#include "domain/commands/DijkstraCommand.hpp"
#include "domain/graph/Graph.hpp"

namespace sp {

// Maps runtime enums (AlgorithmType, PriorityQueueType) to concrete template instantiations.
class AlgorithmFactory {
 public:
  // Benchmark instance: events are compiled away (NullCommandSink).
  static std::unique_ptr<IAlgorithm> create(const AlgorithmConfig& config, Graph graph);
  // Shares one read-only graph between instances (parallel benchmark repetitions).
  static std::unique_ptr<IAlgorithm> create(const AlgorithmConfig& config,
                                            std::shared_ptr<const Graph> graph);

  // Visualization instance: every event is appended to `trace`, which must outlive the algorithm.
  static std::unique_ptr<IAlgorithm> createTraced(const AlgorithmConfig& config,
                                                  Graph graph,
                                                  std::vector<DijkstraCommand>& trace);
};

}  // namespace sp
