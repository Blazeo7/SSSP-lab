#include "domain/graph/Graph.hpp"

#include <cmath>
#include <stdexcept>

namespace sp {

Graph::Graph(int vertex_count, bool directed) : vertex_count_(vertex_count), directed_(directed) {
  if (vertex_count < 0) {
    throw std::invalid_argument("vertex_count must be non-negative");
  }
  adjacency_.resize(static_cast<std::size_t>(vertex_count));
}

void Graph::validate_vertex(int vertex) const {
  if (vertex < 0 || vertex >= vertex_count_) {
    throw std::out_of_range("vertex index is outside the graph");
  }
}

void Graph::add_edge(int from, int to, double weight) {
  validate_vertex(from);
  validate_vertex(to);

  if (!std::isfinite(weight) || weight < 0.0) {
    throw std::invalid_argument("Dijkstra requires finite, non-negative edge weights");
  }

  adjacency_[static_cast<std::size_t>(from)].push_back({to, weight});
  if (!directed_ && from != to) {
    adjacency_[static_cast<std::size_t>(to)].push_back({from, weight});
  }
  ++edge_count_;
}

int Graph::vertex_count() const noexcept {
  return vertex_count_;
}

std::size_t Graph::edge_count() const noexcept {
  return edge_count_;
}

bool Graph::directed() const noexcept {
  return directed_;
}

const std::vector<Edge>& Graph::neighbors(int vertex) const {
  validate_vertex(vertex);
  return adjacency_[static_cast<std::size_t>(vertex)];
}

}  // namespace sp
