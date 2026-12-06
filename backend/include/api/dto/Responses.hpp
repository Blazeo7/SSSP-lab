#pragma once

#include "api/dto/JsonReader.hpp"
#include "application/algorithms/AlgorithmConfig.hpp"
#include "application/graphs/GraphGenerator.hpp"
#include "application/services/BenchmarkService.hpp"
#include "application/services/SimulationService.hpp"
#include "domain/commands/DijkstraCommand.hpp"

namespace sp::api {

// Response mapping: application results -> JSON. Conventions:
//   - keys are camelCase, enum values are snake_case ids from the catalog,
//   - an infinite distance and a missing predecessor are serialized as null.
struct Responses {
  static Json catalog();
  static Json generators();
  static Json graph(const GraphConfig& graph);
  static Json step(std::size_t index, const DijkstraCommand& command);
  static Json step(std::size_t index, const DuanCommand& command);
  static Json simulation(const SimulationResult& result);
  static Json benchmark(const BenchmarkConfig& config, const BenchmarkResult& result);
  static Json error(std::string_view code, std::string_view message, std::string_view field = {});
};

}  // namespace sp::api
