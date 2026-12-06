#include "domain/graph/Graph.hpp"

#include <cmath>
#include <stdexcept>

namespace sp {

Graph::Graph(int vertex_count, bool directed) : vertex_count_(vertex_count), directed_(directed) {
  if (vertex_count < 0) {
    throw std::invalid_argument("vertex_count must be non-negative");
  }
  building_.resize(static_cast<std::size_t>(vertex_count));
}

void Graph::validate_vertex(int vertex) const {
  if (vertex < 0 || vertex >= vertex_count_) {
    throw std::out_of_range("vertex index is outside the graph");
  }
}

void Graph::add_edge(int from, int to, double weight) {
  if (finalized_) {
    throw std::logic_error("cannot add edges to a finalized graph");
  }
  validate_vertex(from);
  validate_vertex(to);

  if (!std::isfinite(weight) || weight < 0.0) {
    throw std::invalid_argument("Dijkstra requires finite, non-negative edge weights");
  }

  building_[static_cast<std::size_t>(from)].push_back({to, weight});
  if (!directed_ && from != to) {
    building_[static_cast<std::size_t>(to)].push_back({from, weight});
  }
  ++edge_count_;
}

void Graph::finalize() {
  if (finalized_) {
    return;
  }

  offsets_.assign(building_.size() + 1, 0);
  for (std::size_t v = 0; v < building_.size(); ++v) {
    offsets_[v + 1] = offsets_[v] + building_[v].size();
  }
  edges_.reserve(offsets_.back());
  for (auto& list : building_) {
    edges_.insert(edges_.end(), list.begin(), list.end());
  }

  building_.clear();
  building_.shrink_to_fit();
  finalized_ = true;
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

bool Graph::finalized() const noexcept {
  return finalized_;
}

}  // namespace sp
