#pragma once

#include <cstddef>

#include "api/dto/Requests.hpp"
#include "application/algorithms/AlgorithmConfig.hpp"
#include "application/graphs/GraphGenerator.hpp"
#include "application/services/BenchmarkService.hpp"

namespace sp::api {

// Size limits. Visualization limits keep traces small enough to ship and render;
// benchmark limits keep a single request from exhausting memory.
struct Limits {
  static constexpr int kSimulationMaxVertices = 2'000;
  static constexpr std::size_t kSimulationMaxEdges = 20'000;
  static constexpr int kBenchmarkMaxVertices = 5'000'000;
  static constexpr std::size_t kBenchmarkMaxEdges = 30'000'000;
  static constexpr std::size_t kBenchmarkMaxSizes = 20;
  static constexpr int kBenchmarkMaxRepetitions = 50;
  static constexpr int kBenchmarkMaxThreads = 256;  // the service caps it at the available cores
  // Duan parameters a simulation may set (the defaults for small graphs give k = 1 or 2).
  static constexpr int kDuanMaxK = 8;
  static constexpr int kDuanMaxT = 8;
};

struct SimulationInput {
  AlgorithmConfig config;
  GraphConfig graph;
};

// Validation step of the request flow: DTO -> validated application config.
// Throws ValidationError (field path + reason) on the first problem found.
class RequestValidator {
 public:
  static SimulationInput validate(SimulationRequestDto dto);
  static GeneratorConfig validateGenerate(const GeneratorDto& dto);
  static BenchmarkConfig validate(const BenchmarkRequestDto& dto);
};

}  // namespace sp::api
