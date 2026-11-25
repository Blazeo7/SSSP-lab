#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "application/algorithms/AlgorithmConfig.hpp"

namespace sp {

enum class GraphGeneratorType {
  Random,    // sparse/dense random graph with a given average degree
  Grid,      // ~sqrt(n) x sqrt(n) lattice (road-network-like, large diameter)
  Complete,  // every pair connected (densest case, m = Theta(n^2))
};

struct GeneratorConfig {
  GraphGeneratorType type{GraphGeneratorType::Random};
  int vertex_count{10};
  // Random only: directed -> average out-degree, undirected -> average degree.
  double average_degree{4.0};
  bool directed{true};
  // Random only: first build a random spanning tree rooted at vertex 0 so every vertex is
  // reachable from source 0 (otherwise benchmarks may only explore a small component).
  bool connected{true};
  double min_weight{1.0};
  double max_weight{100.0};
  bool integer_weights{true};
  std::uint64_t seed{42};
};

struct GeneratorInfo {
  GraphGeneratorType type;
  std::string id;
  std::string name;
  std::string description;
};

class GraphGenerator {
 public:
  static GraphConfig generate(const GeneratorConfig& config);

  // Number of edges `generate` will produce; lets callers enforce size limits up front.
  static std::size_t edgeCount(const GeneratorConfig& config);

  static const std::vector<GeneratorInfo>& generators();
  static std::optional<GraphGeneratorType> parseType(std::string_view id);
  static std::string_view toId(GraphGeneratorType type);
};

}  // namespace sp
