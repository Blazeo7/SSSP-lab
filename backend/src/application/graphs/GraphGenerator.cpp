#include "application/graphs/GraphGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <stdexcept>

namespace sp {

namespace {

class WeightSampler {
 public:
  WeightSampler(const GeneratorConfig& config, std::mt19937_64& rng)
      : rng_(rng),
        integer_(config.integer_weights),
        real_(config.min_weight, config.max_weight),
        int_(static_cast<long long>(std::ceil(config.min_weight)),
             static_cast<long long>(std::floor(config.max_weight))) {}

  double operator()() {
    return integer_ ? static_cast<double>(int_(rng_)) : real_(rng_);
  }

 private:
  std::mt19937_64& rng_;
  bool integer_;
  std::uniform_real_distribution<double> real_;
  std::uniform_int_distribution<long long> int_;
};

int gridColumns(int vertex_count) {
  return std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(vertex_count)))));
}

std::size_t gridUndirectedEdges(int n) {
  const int cols = gridColumns(n);
  std::size_t count = 0;
  for (int v = 0; v < n; ++v) {
    if ((v % cols) + 1 < cols && v + 1 < n) ++count;
    if (v + cols < n) ++count;
  }
  return count;
}

std::size_t randomEdgeCount(const GeneratorConfig& config) {
  const auto n = static_cast<double>(config.vertex_count);
  const double target = config.directed ? n * config.average_degree : n * config.average_degree / 2.0;
  auto count = static_cast<std::size_t>(std::llround(std::max(0.0, target)));
  if (config.connected && config.vertex_count > 1) {
    count = std::max(count, static_cast<std::size_t>(config.vertex_count - 1));
  }
  return count;
}

void generateRandom(const GeneratorConfig& config, std::mt19937_64& rng, GraphConfig& graph) {
  const int n = config.vertex_count;
  const std::size_t total = randomEdgeCount(config);
  WeightSampler weight(config, rng);

  if (config.connected && n > 1) {
    // Random recursive tree over a shuffled vertex order that starts at vertex 0.
    std::vector<int> order(static_cast<std::size_t>(n));
    std::iota(order.begin(), order.end(), 0);
    std::shuffle(order.begin() + 1, order.end(), rng);
    for (int i = 1; i < n; ++i) {
      std::uniform_int_distribution<int> parent(0, i - 1);
      graph.edges.push_back({order[static_cast<std::size_t>(parent(rng))],
                             order[static_cast<std::size_t>(i)], weight()});
    }
  }

  if (n < 2) {
    return;
  }

  std::uniform_int_distribution<int> vertex(0, n - 1);
  while (graph.edges.size() < total) {
    const int from = vertex(rng);
    const int to = vertex(rng);
    if (from != to) {
      graph.edges.push_back({from, to, weight()});
    }
  }
}

void generateGrid(const GeneratorConfig& config, std::mt19937_64& rng, GraphConfig& graph) {
  const int n = config.vertex_count;
  const int cols = gridColumns(n);
  WeightSampler weight(config, rng);

  auto connect = [&](int a, int b) {
    graph.edges.push_back({a, b, weight()});
    if (config.directed) {
      graph.edges.push_back({b, a, weight()});
    }
  };

  for (int v = 0; v < n; ++v) {
    if ((v % cols) + 1 < cols && v + 1 < n) connect(v, v + 1);
    if (v + cols < n) connect(v, v + cols);
  }
}

void generateComplete(const GeneratorConfig& config, std::mt19937_64& rng, GraphConfig& graph) {
  const int n = config.vertex_count;
  WeightSampler weight(config, rng);

  for (int u = 0; u < n; ++u) {
    for (int v = config.directed ? 0 : u + 1; v < n; ++v) {
      if (u != v) {
        graph.edges.push_back({u, v, weight()});
      }
    }
  }
}

}  // namespace

std::size_t GraphGenerator::edgeCount(const GeneratorConfig& config) {
  const auto n = static_cast<std::size_t>(std::max(0, config.vertex_count));
  switch (config.type) {
    case GraphGeneratorType::Random:
      return randomEdgeCount(config);
    case GraphGeneratorType::Grid:
      return gridUndirectedEdges(config.vertex_count) * (config.directed ? 2 : 1);
    case GraphGeneratorType::Complete:
      return n < 2 ? 0 : (config.directed ? n * (n - 1) : n * (n - 1) / 2);
  }
  return 0;
}

GraphConfig GraphGenerator::generate(const GeneratorConfig& config) {
  if (config.vertex_count < 0) {
    throw std::invalid_argument("vertex_count must be non-negative");
  }
  if (!(config.min_weight >= 0.0) || config.max_weight < config.min_weight) {
    throw std::invalid_argument("weights must satisfy 0 <= min_weight <= max_weight");
  }
  if (config.integer_weights && std::ceil(config.min_weight) > std::floor(config.max_weight)) {
    throw std::invalid_argument("no integer lies in [min_weight, max_weight]");
  }

  GraphConfig graph;
  graph.vertex_count = config.vertex_count;
  graph.directed = config.directed;
  graph.edges.reserve(edgeCount(config));

  std::mt19937_64 rng(config.seed);
  switch (config.type) {
    case GraphGeneratorType::Random:
      generateRandom(config, rng, graph);
      break;
    case GraphGeneratorType::Grid:
      generateGrid(config, rng, graph);
      break;
    case GraphGeneratorType::Complete:
      generateComplete(config, rng, graph);
      break;
  }
  return graph;
}

const std::vector<GeneratorInfo>& GraphGenerator::generators() {
  static const std::vector<GeneratorInfo> generators{
      {GraphGeneratorType::Random, "random", "Random graph",
       "Uniform random edges with a given average degree; optionally a spanning tree from vertex 0 "
       "guarantees reachability."},
      {GraphGeneratorType::Grid, "grid", "Grid",
       "Square lattice with 4-neighbourhood; sparse with large diameter, similar to road networks."},
      {GraphGeneratorType::Complete, "complete", "Complete graph",
       "Every pair of vertices is connected; the densest case (m = n^2)."},
  };
  return generators;
}

std::optional<GraphGeneratorType> GraphGenerator::parseType(std::string_view id) {
  for (const auto& info : generators()) {
    if (info.id == id) {
      return info.type;
    }
  }
  return std::nullopt;
}

std::string_view GraphGenerator::toId(GraphGeneratorType type) {
  for (const auto& info : generators()) {
    if (info.type == type) {
      return info.id;
    }
  }
  throw std::invalid_argument("Generator missing from registry");
}

}  // namespace sp
