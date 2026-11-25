#include "application/services/SimulationService.hpp"

#include "application/algorithms/AlgorithmFactory.hpp"

namespace sp {

SimulationResult SimulationService::simulate(const AlgorithmConfig& config,
                                             const GraphConfig& graph) const {
  SimulationResult result;
  result.config = config;

  // `result.events` outlives `algorithm`, which only holds a reference to it.
  auto algorithm = AlgorithmFactory::createTraced(config, buildGraph(graph), result.events);
  algorithm->run();

  result.distances = algorithm->distances();
  result.predecessors = algorithm->predecessors();
  return result;
}

}  // namespace sp
