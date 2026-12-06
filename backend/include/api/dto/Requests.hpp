#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "api/dto/JsonReader.hpp"
#include "application/algorithms/AlgorithmConfig.hpp"

namespace sp::api {

// Request DTOs: a 1:1 structural image of the JSON body. `fromJson` checks only presence and
// JSON types; semantic checks (ranges, known ids, limits) live in RequestValidator.

// { "vertexCount": 4, "directed": true, "edges": [{ "from": 0, "to": 1, "weight": 2.5 }] }
struct GraphDto {
  GraphConfig graph;

  static GraphDto fromJson(const JsonReader& json);
};

// { "type": "random", "vertexCount": 20, "averageDegree": 3, "directed": false,
//   "connected": true, "minWeight": 1, "maxWeight": 10, "integerWeights": true, "seed": 42 }
struct GeneratorDto {
  std::string type;
  std::optional<int> vertex_count;  // absent in benchmark requests (vertexCounts is used)
  double average_degree;
  bool directed;
  bool connected;
  double min_weight;
  double max_weight;
  bool integer_weights;
  std::uint64_t seed;

  static GeneratorDto fromJson(const JsonReader& json);
};

// { "algorithm": "duan", "queue": "binary_heap", "source": 0, "graph": GraphDto,
//   "parameters": { "k": 2, "t": 1 } }   (parameters optional, Duan only)
struct DuanParametersDto {
  int k;
  int t;
};

struct SimulationRequestDto {
  std::string algorithm;
  std::string queue;
  int source;
  GraphDto graph;
  std::optional<DuanParametersDto> parameters;

  static SimulationRequestDto fromJson(const Json& body);
};

struct VariantDto {
  std::string algorithm;
  std::string queue;
};

// { "graph": GeneratorDto, "vertexCounts": [1000, 10000], "repetitions": 5, "threads": 1,
//   "variants": [{ "algorithm": "dijkstra", "queue": "fibonacci_heap" }] }   (variants optional)
struct BenchmarkRequestDto {
  GeneratorDto graph;
  std::vector<int> vertex_counts;
  std::optional<std::vector<VariantDto>> variants;
  int repetitions;
  int threads;  // 1 = sequential (default), 0 = all worker cores

  static BenchmarkRequestDto fromJson(const Json& body);
};

}  // namespace sp::api
