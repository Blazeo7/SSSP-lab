#pragma once

#ifndef STEPPED_DUAN_TPP
#include "SteppedDuan.hpp"
#endif

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

namespace sp {

template <PriorityQueue Q, typename Sink>
SteppedDuan<Q, Sink>::SteppedDuan(std::shared_ptr<const Graph> graph,
                                  Q queue,
                                  Sink sink,
                                  int source)
    : SteppedDuan(graph, std::move(queue), std::move(sink), source,
                  DuanParameters::forVertexCount(graph->vertex_count())) {}

template <PriorityQueue Q, typename Sink>
SteppedDuan<Q, Sink>::SteppedDuan(std::shared_ptr<const Graph> graph,
                                  Q queue,
                                  Sink sink,
                                  int source,
                                  DuanParameters parameters)
    : graph_(std::move(graph)),
      base_queue_(std::move(queue)),
      sink_(std::move(sink)),
      source_(source),
      parameters_(parameters),
      levels_(duan_detail::levelsFor(graph_->vertex_count(), parameters.t)),
      distances_(graph_->vertex_count(), INF),
      predecessors_(graph_->vertex_count(), -1),
      complete_(graph_->vertex_count(), false) {
  if (source < 0 || source >= graph_->vertex_count()) {
    throw std::out_of_range("Invalid source vertex");
  }
  if (parameters.k < 1 || parameters.t < 1) {
    throw std::invalid_argument("Duan parameters k and t must be at least 1");
  }
  base_queue_.clear();
}

template <PriorityQueue Q, typename Sink>
bool SteppedDuan<Q, Sink>::step() {
  if (finished_) {
    return false;
  }
  run();
  return true;
}

template <PriorityQueue Q, typename Sink>
void SteppedDuan<Q, Sink>::run() {
  if (finished_) {
    return;
  }

  emit({.action = DuanAction::AlgorithmStarted, .level = levels_, .parameters = parameters_});
  distances_[source_] = 0.0;
  bmssp(levels_, INF, {source_});
  emit({.action = DuanAction::AlgorithmFinished});

  finished_ = true;
}

template <PriorityQueue Q, typename Sink>
void SteppedDuan<Q, Sink>::runFast() {
  std::fill(distances_.begin(), distances_.end(), INF);
  std::fill(predecessors_.begin(), predecessors_.end(), -1);
  std::fill(complete_.begin(), complete_.end(), false);
  finished_ = false;
  run();
}

template <PriorityQueue Q, typename Sink>
const std::vector<double>& SteppedDuan<Q, Sink>::distances() const noexcept {
  return distances_;
}

template <PriorityQueue Q, typename Sink>
const std::vector<int>& SteppedDuan<Q, Sink>::predecessors() const noexcept {
  return predecessors_;
}

template <PriorityQueue Q, typename Sink>
DuanParameters SteppedDuan<Q, Sink>::parameters() const noexcept {
  return parameters_;
}

template <PriorityQueue Q, typename Sink>
int SteppedDuan<Q, Sink>::levels() const noexcept {
  return levels_;
}

template <PriorityQueue Q, typename Sink>
bool SteppedDuan<Q, Sink>::finished() const noexcept {
  return finished_;
}

template <PriorityQueue Q, typename Sink>
void SteppedDuan<Q, Sink>::emit(DuanCommand command) {
  if constexpr (Sink::enabled) {
    sink_.emit(command);
  }
}

// BMSSP (Algorithm 3). Completes every vertex whose shortest path goes through `sources` and is
// shorter than `bound`, unless it runs out of budget first. Returns B' <= bound and U: every
// vertex the call is responsible for that lies below B' is complete, and U lists them.
template <PriorityQueue Q, typename Sink>
typename SteppedDuan<Q, Sink>::CallResult SteppedDuan<Q, Sink>::bmssp(
    int level, double bound, const std::vector<int>& sources) {
  emit({.action = DuanAction::CallStarted, .level = level, .bound = bound, .vertices = sources});
  if (level == 0) {
    return baseCase(bound, sources);
  }

  // 1. Shrink the frontier: only pivots go into D.
  const Pivots found = findPivots(level, bound, sources);
  Frontier frontier;
  for (const int pivot : found.pivots) {
    insert(level, frontier, pivot, distances_[pivot]);
  }

  // 2. Process D batch by batch, nearest first, until it is empty or the budget is used.
  const std::size_t batch_size = duan_detail::batchSize(level, parameters_.t);
  const std::size_t budget = duan_detail::budget(level, parameters_);
  std::vector<int> completed;
  double result = bound;

  while (completed.size() < budget && !frontier.empty()) {
    Batch batch = pull(level, frontier, batch_size, bound);

    // A vertex a lower level completed can still sit in this D with an older key.
    std::erase_if(batch.vertices, [this](int v) { return complete_[v]; });
    if (batch.vertices.empty()) {
      result = std::min(batch.bound, bound);
      continue;
    }

    // 3. Recurse on the batch: it completes what lies below the batch's bound (or less).
    const CallResult child = bmssp(level - 1, batch.bound, batch.vertices);
    result = std::min(child.bound, bound);
    completed.insert(completed.end(), child.completed.begin(), child.completed.end());

    // 4. Relax the edges of the newly completed vertices. A key in [B_i, B) can belong anywhere
    //    in D (insert); a key in [B'_i, B_i) is below everything left in D (batch prepend). The
    //    comparison is <=, so a vertex a lower level already improved is routed again (Remark 3.4).
    std::vector<int> to_prepend;
    for (const int u : child.completed) {
      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        const double candidate = distances_[u] + edge.weight;
        if (candidate > distances_[v]) {
          continue;
        }
        lower(level, u, edge, candidate);

        if (candidate >= batch.bound && candidate < bound) {
          insert(level, frontier, v, candidate);
        } else if (candidate >= child.bound && candidate < batch.bound) {
          to_prepend.push_back(v);
        }
      }
    }

    // Batch vertices the child left incomplete go back to the front of D too.
    for (const int x : batch.vertices) {
      if (distances_[x] >= child.bound && distances_[x] < batch.bound) {
        to_prepend.push_back(x);
      }
    }
    batchPrepend(level, frontier, to_prepend);
  }

  // 5. U also gains the vertices of W below B': the short trees of sources that were not pivots,
  //    which the Bellman-Ford rounds of FindPivots already completed.
  std::vector<int> from_reached;
  for (const int x : found.reached) {
    if (distances_[x] < result && !complete_[x]) {
      complete(x);
      from_reached.push_back(x);
    }
  }
  if (!from_reached.empty()) {
    emit({.action = DuanAction::VerticesCompleted, .level = level, .vertices = from_reached});
    completed.insert(completed.end(), from_reached.begin(), from_reached.end());
  }

  emit({.action = DuanAction::CallFinished,
        .level = level,
        .bound = result,
        .vertices = completed});
  return {result, std::move(completed)};
}

// FindPivots (Algorithm 1). k Bellman-Ford rounds from the sources, below the bound, collect the
// reached set W. If W grows beyond k * |S|, every source stays a pivot. Otherwise a source is a
// pivot only if it reaches at least k vertices of W over tight edges (d[u] + w == d[v]); the
// other sources have small trees that the rounds already completed.
//
// With equal path lengths the tight edges form a DAG rather than the paper's forest, so each
// source runs its own search; a vertex may count for several sources, which only adds pivots.
template <PriorityQueue Q, typename Sink>
typename SteppedDuan<Q, Sink>::Pivots SteppedDuan<Q, Sink>::findPivots(
    int level, double bound, const std::vector<int>& sources) {
  const auto k = static_cast<std::size_t>(parameters_.k);
  std::vector<int> reached = sources;
  std::set<int> in_reached(sources.begin(), sources.end());

  std::vector<int> previous = sources;
  for (int round = 1; round <= parameters_.k && !previous.empty(); ++round) {
    std::vector<int> current;
    std::set<int> in_current;
    for (const int u : previous) {
      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        const double candidate = distances_[u] + edge.weight;
        if (candidate > distances_[v]) {
          continue;
        }
        lower(level, u, edge, candidate);
        if (candidate >= bound) {
          continue;
        }
        // A vertex improved again in a later round must relax its edges again.
        if (in_current.insert(v).second) {
          current.push_back(v);
        }
        if (in_reached.insert(v).second) {
          reached.push_back(v);
        }
      }
    }
    emit({.action = DuanAction::PivotRound, .level = level, .round = round, .vertices = current});

    if (reached.size() > k * sources.size()) {
      emit({.action = DuanAction::PivotsChosen,
            .level = level,
            .overflow = true,
            .vertices = sources,
            .others = reached});
      return {sources, reached};
    }
    previous = std::move(current);
  }

  std::vector<int> pivots;
  for (const int root : sources) {
    // Depth-first search over tight edges inside W, stopped at the k-th vertex found.
    std::set<int> found{root};
    std::vector<int> stack{root};
    while (found.size() < k && !stack.empty()) {
      const int u = stack.back();
      stack.pop_back();
      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        const bool tight = distances_[u] + edge.weight == distances_[v];
        if (tight && in_reached.contains(v) && found.insert(v).second) {
          stack.push_back(v);
          if (found.size() >= k) {
            break;
          }
        }
      }
    }
    if (found.size() >= k) {
      pivots.push_back(root);
    }
  }

  emit({.action = DuanAction::PivotsChosen, .level = level, .vertices = pivots, .others = reached});
  return {pivots, reached};
}

// BaseCase (Algorithm 2): a Dijkstra from the sources, below the bound, that stops after k + 1
// pops. It keeps popping while the next key equals the last one, so the returned bound B' is
// strictly above every vertex it completed.
template <PriorityQueue Q, typename Sink>
typename SteppedDuan<Q, Sink>::CallResult SteppedDuan<Q, Sink>::baseCase(
    double bound, const std::vector<int>& sources) {
  Q heap = base_queue_;
  std::map<int, typename Q::Handle> handles;
  std::map<int, double> keys;
  std::set<int> popped;

  const auto push = [&](int v, double key) {
    if (const auto it = keys.find(v); it != keys.end()) {
      if (it->second <= key) {
        return;
      }
      heap.decreaseKey(handles.at(v), key);
      it->second = key;
    } else {
      handles.emplace(v, heap.push(QueueEntry{static_cast<std::size_t>(v), key}));
      keys.emplace(v, key);
    }
    emit({.action = DuanAction::QueueInserted, .level = 0, .vertex = v, .new_distance = key});
  };

  for (const int x : sources) {
    push(x, distances_[x]);
  }

  const auto limit = static_cast<std::size_t>(parameters_.k) + 1;
  std::vector<int> completed;
  double last = -INF;
  double result = bound;

  while (!heap.empty()) {
    if (completed.size() >= limit && heap.top().priority != last) {
      result = heap.top().priority;
      break;
    }

    const QueueEntry entry = heap.pop();
    const int u = static_cast<int>(entry.nodeId);
    handles.erase(u);
    keys.erase(u);
    popped.insert(u);
    complete(u);
    completed.push_back(u);
    last = entry.priority;
    emit({.action = DuanAction::VertexExtracted,
          .level = 0,
          .vertex = u,
          .new_distance = distances_[u]});

    for (const Edge& edge : graph_->neighbors(u)) {
      const int v = edge.to;
      const double candidate = distances_[u] + edge.weight;
      if (popped.contains(v) || candidate > distances_[v] || candidate >= bound) {
        continue;
      }
      lower(0, u, edge, candidate);
      push(v, candidate);
    }
  }

  emit({.action = DuanAction::CallFinished, .level = 0, .bound = result, .vertices = completed});
  return {result, std::move(completed)};
}

// D keeps the smaller key of a vertex.
template <PriorityQueue Q, typename Sink>
void SteppedDuan<Q, Sink>::insert(int level, Frontier& frontier, int vertex, double key) {
  const auto [it, added] = frontier.emplace(vertex, key);
  if (!added) {
    if (it->second <= key) {
      return;
    }
    it->second = key;
  }
  emit({.action = DuanAction::QueueInserted,
        .level = level,
        .vertex = vertex,
        .new_distance = key});
}

// Adds vertices whose keys (their current distances) are below everything left in D.
template <PriorityQueue Q, typename Sink>
void SteppedDuan<Q, Sink>::batchPrepend(int level,
                                        Frontier& frontier,
                                        const std::vector<int>& vertices) {
  DuanCommand command{.action = DuanAction::QueuePrepended, .level = level};
  for (const int v : vertices) {
    const double key = distances_[v];
    const auto [it, added] = frontier.emplace(v, key);
    if (!added) {
      if (it->second <= key) {
        continue;
      }
      it->second = key;
    }
    command.vertices.push_back(v);
    command.keys.push_back(key);
  }
  if (!command.vertices.empty()) {
    emit(std::move(command));
  }
}

// Takes the `count` smallest keys out of D, plus every key equal to the largest one taken. The
// batch bound is the smallest key left, or the call's bound if D is now empty.
template <PriorityQueue Q, typename Sink>
typename SteppedDuan<Q, Sink>::Batch SteppedDuan<Q, Sink>::pull(int level,
                                                               Frontier& frontier,
                                                               std::size_t count,
                                                               double bound) {
  std::vector<std::pair<double, int>> by_key;
  for (const auto& [vertex, key] : frontier) {
    by_key.emplace_back(key, vertex);
  }
  std::sort(by_key.begin(), by_key.end());

  std::size_t taken = std::min(count, by_key.size());
  while (taken < by_key.size() && by_key[taken].first == by_key[taken - 1].first) {
    ++taken;
  }

  Batch batch{{}, taken < by_key.size() ? by_key[taken].first : bound};
  for (std::size_t i = 0; i < taken; ++i) {
    batch.vertices.push_back(by_key[i].second);
    frontier.erase(by_key[i].second);
  }
  emit({.action = DuanAction::QueuePulled,
        .level = level,
        .bound = batch.bound,
        .vertices = batch.vertices});
  return batch;
}

// Applies a relaxation that is at least as short as the current distance; only a strictly
// shorter one changes the distance and predecessor (so zero-weight cycles stay acyclic).
template <PriorityQueue Q, typename Sink>
void SteppedDuan<Q, Sink>::lower(int level, int from, const Edge& edge, double candidate) {
  const int v = edge.to;
  if (candidate >= distances_[v]) {
    return;
  }
  emit({.action = DuanAction::EdgeRelaxed,
        .level = level,
        .vertex = from,
        .other_vertex = v,
        .edge_weight = edge.weight,
        .old_distance = distances_[v],
        .new_distance = candidate});
  distances_[v] = candidate;
  predecessors_[v] = from;
}

template <PriorityQueue Q, typename Sink>
void SteppedDuan<Q, Sink>::complete(int vertex) {
  complete_[vertex] = true;
}

}  // namespace sp
