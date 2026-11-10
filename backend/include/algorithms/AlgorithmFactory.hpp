#pragma once

#include <memory>

#include "algorithms/AlgorithmConfig.hpp"
#include "algorithms/IAlgorithm.hpp"
#include "graph/Graph.hpp"

namespace sp {

class AlgorithmFactory {
 public:
  static std::unique_ptr<IAlgorithm> create(const AlgorithmConfig& config);

 private:
  static Graph buildGraph(const GraphConfig& config);
  static std::unique_ptr<IAlgorithm> createDijkstra(const AlgorithmConfig& config, Graph graph);
};

}  // namespace sp
