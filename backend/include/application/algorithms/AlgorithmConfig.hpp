#pragma once

#include <vector>

#include "domain/algorithms/AlgorithmType.hpp"

namespace sp {

struct EdgeConfig {
  int from;
  int to;
  double weight;
};

struct GraphConfig {
  int vertex_count;
  bool directed{true};
  std::vector<EdgeConfig> edges;
};

struct AlgorithmConfig {
  AlgorithmType algorithm;
  PriorityQueueType queue;
  GraphConfig graph;

  int source;
};

enum class ExecutionMode { Interactive, Benchmark };

}  // namespace sp
