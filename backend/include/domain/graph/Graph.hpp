#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "domain/graph/Edge.hpp"

namespace sp {

// Adjacency list. Edges are collected per vertex by add_edge; finalize() then packs them into one
// contiguous array (compressed sparse row), so reaching a vertex's edges costs one offset lookup
// instead of a separately allocated vector per vertex. Algorithms work either way, but benchmarks
// use finalized graphs.
class Graph {
 public:
  explicit Graph(int vertex_count, bool directed = true);

  void add_edge(int from, int to, double weight);

  // Packs the edges into CSR form. No edges can be added afterwards.
  void finalize();

  [[nodiscard]] int vertex_count() const noexcept;
  [[nodiscard]] std::size_t edge_count() const noexcept;
  [[nodiscard]] bool directed() const noexcept;
  [[nodiscard]] bool finalized() const noexcept;

  // Hot path of every algorithm: inline and unchecked. Requires 0 <= vertex < vertex_count().
  [[nodiscard]] std::span<const Edge> neighbors(int vertex) const noexcept {
    const auto index = static_cast<std::size_t>(vertex);
    if (finalized_) {
      return {edges_.data() + offsets_[index], edges_.data() + offsets_[index + 1]};
    }
    return building_[index];
  }

 private:
  void validate_vertex(int vertex) const;

  int vertex_count_{0};
  bool directed_{true};
  bool finalized_{false};
  std::size_t edge_count_{0};

  std::vector<std::vector<Edge>> building_;  // before finalize()
  std::vector<std::size_t> offsets_;         // CSR: vertex v's edges are [offsets_[v], offsets_[v+1])
  std::vector<Edge> edges_;
};

// Finalizes the graph and shares it read-only (algorithm constructors that take a Graph by value).
inline std::shared_ptr<const Graph> finalized(Graph graph) {
  graph.finalize();
  return std::make_shared<const Graph>(std::move(graph));
}

}  // namespace sp
