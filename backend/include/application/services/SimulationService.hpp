#pragma once

#include <vector>

#include "application/algorithms/AlgorithmConfig.hpp"
#include "domain/commands/DijkstraCommand.hpp"

namespace sp {

struct SimulationResult {
  AlgorithmConfig config;
  // Every visualizable step in execution order. The client replays it (forward/backward/seek),
  // so the backend keeps no per-simulation state.
  std::vector<DijkstraCommand> events;
  std::vector<double> distances;
  std::vector<int> predecessors;
};

class SimulationService {
 public:
  [[nodiscard]] SimulationResult simulate(const AlgorithmConfig& config,
                                          const GraphConfig& graph) const;
};

}  // namespace sp
