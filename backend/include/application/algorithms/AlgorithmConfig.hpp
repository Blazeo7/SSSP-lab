#pragma once

#include <optional>
#include <vector>

#include "domain/algorithms/AlgorithmType.hpp"
#include "domain/algorithms/duan/DuanParameters.hpp"
#include "domain/graph/Graph.hpp"

namespace sp {

struct EdgeConfig {
  int from;
  int to;
  double weight;
};

// Plain edge-list description of a graph (what the client sends / what generators produce).
struct GraphConfig {
  int vertex_count{0};
  bool directed{true};
  std::vector<EdgeConfig> edges;
};

// Which algorithm to run, on which queue, from which source. The graph is passed separately
// so that one generated graph can be reused for several configurations (benchmarks).
struct AlgorithmConfig {
  AlgorithmType algorithm;
  PriorityQueueType queue;
  int source{0};
  // Duan only; absent means the defaults for the graph's size (DuanParameters::forVertexCount).
  std::optional<DuanParameters> duan_parameters{};
};

// Builds the adjacency-list graph. Throws std::invalid_argument / std::out_of_range on bad input.
Graph buildGraph(const GraphConfig& config);

}  // namespace sp
