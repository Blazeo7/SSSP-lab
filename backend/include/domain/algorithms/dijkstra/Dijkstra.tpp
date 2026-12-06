#pragma once

#ifndef DIJKSTRA_TPP
#include "Dijkstra.hpp"
#endif

#include <stdexcept>

namespace sp {

template <PriorityQueue Q, typename Sink>
Dijkstra<Q, Sink>::Dijkstra(std::shared_ptr<const Graph> graph, Q queue, Sink sink, int source)
    : graph_(std::move(graph)),
      queue_(std::move(queue)),
      sink_(std::move(sink)),
      source_(source),
      distances_(graph_->vertex_count(), INF),
      predecessors_(graph_->vertex_count(), -1),
      settled_(graph_->vertex_count(), false),
      handles_(graph_->vertex_count()) {
  const std::size_t vertex_count = static_cast<std::size_t>(graph_->vertex_count());

  if (source < 0 || static_cast<std::size_t>(source) >= vertex_count) {
    throw std::out_of_range("Invalid source vertex");
  }

  queue_.clear();
}

template <PriorityQueue Q, typename Sink>
Dijkstra<Q, Sink>::Dijkstra(Graph graph, Q queue, Sink sink, int source)
    : Dijkstra(std::make_shared<const Graph>(std::move(graph)), std::move(queue), std::move(sink),
               source) {}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::reset() {
  queue_.clear();

  std::fill(distances_.begin(), distances_.end(), INF);
  std::fill(predecessors_.begin(), predecessors_.end(), -1);
  std::fill(settled_.begin(), settled_.end(), false);

  for (auto& handle : handles_) {
    handle.reset();
  }

  phase_ = DijkstraPhase::Initialize;
  current_vertex_ = -1;
  current_neighbors_ = nullptr;
  current_edge_ = Edge{-1, 0.0};
  edge_index_ = 0;
}

template <PriorityQueue Q, typename Sink>
bool Dijkstra<Q, Sink>::step() {
  if (finished()) {
    return false;
  }

  switch (phase_) {
    case DijkstraPhase::Initialize:
      initializeSource();
      phase_ = DijkstraPhase::ExtractMin;
      return true;

    case DijkstraPhase::ExtractMin:
      if (queue_.empty()) {
        finish();
        return true;
      }

      extractMin();
      phase_ = DijkstraPhase::ExamineEdge;
      return true;

    case DijkstraPhase::ExamineEdge:
      if (edge_index_ >= current_neighbors_->size()) {
        emit({DijkstraAction::VertexSettled, current_vertex_});

        current_vertex_ = -1;
        current_neighbors_ = nullptr;
        phase_ = DijkstraPhase::ExtractMin;
        return true;
      }

      current_edge_ = (*current_neighbors_)[edge_index_++];

      emit({DijkstraAction::EdgeExamined, current_vertex_, current_edge_.to,
            current_edge_.weight});

      phase_ = DijkstraPhase::RelaxEdge;
      return true;

    case DijkstraPhase::RelaxEdge:
      relaxCurrentEdge();
      phase_ = DijkstraPhase::ExamineEdge;
      return true;

    case DijkstraPhase::Finished:
      return false;
  }

  return false;
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::run() {
  while (step()) {
  }
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::runFast() {
  reset();
  initializeSource();

  while (!queue_.empty()) {
    const QueueEntry entry = queue_.pop();
    const int u = entry.nodeId;

    handles_[u].reset();

    if (settled_[u]) {
      continue;
    }

    settled_[u] = true;

    for (const Edge& edge : graph_->neighbors(u)) {
      relax(u, edge);
    }
  }

  finish();
}

template <PriorityQueue Q, typename Sink>
const std::vector<double>& Dijkstra<Q, Sink>::distances() const noexcept {
  return distances_;
}

template <PriorityQueue Q, typename Sink>
const std::vector<int>& Dijkstra<Q, Sink>::predecessors() const noexcept {
  return predecessors_;
}

template <PriorityQueue Q, typename Sink>
const std::vector<bool>& Dijkstra<Q, Sink>::settled() const noexcept {
  return settled_;
}

template <PriorityQueue Q, typename Sink>
DijkstraPhase Dijkstra<Q, Sink>::phase() const noexcept {
  return phase_;
}

template <PriorityQueue Q, typename Sink>
int Dijkstra<Q, Sink>::currentVertex() const noexcept {
  return current_vertex_;
}

template <PriorityQueue Q, typename Sink>
std::size_t Dijkstra<Q, Sink>::currentEdgeIndex() const noexcept {
  return edge_index_;
}

template <PriorityQueue Q, typename Sink>
bool Dijkstra<Q, Sink>::finished() const noexcept {
  return phase_ == DijkstraPhase::Finished;
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::emit(const DijkstraCommand& command) {
  if constexpr (Sink::enabled) {
    sink_.emit(command);
  }
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::initializeSource() {
  distances_[source_] = 0.0;
  handles_[source_] = queue_.push(QueueEntry{static_cast<std::size_t>(source_), 0.0});

  emit({DijkstraAction::SourceInitialized, source_, -1, 0.0, INF, 0.0});
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::extractMin() {
  const QueueEntry entry = queue_.pop();
  const int u = entry.nodeId;

  handles_[u].reset();
  settled_[u] = true;

  current_vertex_ = u;
  current_neighbors_ = &graph_->neighbors(u);
  edge_index_ = 0;

  emit({DijkstraAction::VertexExtracted, u, -1, 0.0, distances_[u], distances_[u]});
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::relaxCurrentEdge() {
  const int u = current_vertex_;
  const int v = current_edge_.to;

  const double old_distance = distances_[v];
  const double candidate = distances_[u] + current_edge_.weight;

  const bool improved = !settled_[v] && candidate < old_distance;

  relax(u, current_edge_);

  emit({improved ? DijkstraAction::EdgeRelaxed : DijkstraAction::EdgeNotRelaxed, u, v,
        current_edge_.weight, old_distance, distances_[v]});
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::relax(int u, const Edge& edge) {
  const int v = edge.to;

  if (settled_[v]) {
    return;
  }

  const double candidate = distances_[u] + edge.weight;

  if (candidate >= distances_[v]) {
    return;
  }

  distances_[v] = candidate;
  predecessors_[v] = u;

  if (handles_[v].has_value()) {
    queue_.decreaseKey(*handles_[v], candidate);
  } else {
    handles_[v] = queue_.push(QueueEntry{static_cast<std::size_t>(v), candidate});
  }
}

template <PriorityQueue Q, typename Sink>
void Dijkstra<Q, Sink>::finish() {
  phase_ = DijkstraPhase::Finished;
  current_vertex_ = -1;
  current_neighbors_ = nullptr;

  emit({DijkstraAction::AlgorithmFinished});
}

}  // namespace sp
