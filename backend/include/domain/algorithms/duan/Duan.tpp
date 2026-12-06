#pragma once

#ifndef DUAN_TPP
#include "Duan.hpp"
#endif

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace sp {

inline DuanParameters DuanParameters::forVertexCount(int vertex_count) {
  const double log_n = vertex_count > 1 ? std::log2(static_cast<double>(vertex_count)) : 0.0;
  return {std::max(1, static_cast<int>(std::floor(std::cbrt(log_n)))),
          std::max(1, static_cast<int>(std::floor(std::pow(log_n, 2.0 / 3.0))))};
}

namespace duan_detail {

// 2^exponent, saturated so that budgets of huge levels cannot overflow.
inline std::size_t pow2(long long exponent) {
  constexpr int kMaxShift = std::numeric_limits<std::size_t>::digits - 2;
  return std::size_t{1} << std::clamp<long long>(exponent, 0, kMaxShift);
}

// Top level L = ceil(ceil(log2 n) / t), so that 2^(L * t) >= n.
inline int levelsFor(int vertex_count, int t) {
  const int log_n = std::bit_width(static_cast<unsigned>(std::max(vertex_count, 1) - 1));
  return (log_n + t - 1) / t;
}

}  // namespace duan_detail

template <PriorityQueue Q>
Duan<Q>::Duan(std::shared_ptr<const Graph> graph, Q queue, int source)
    : Duan(graph, std::move(queue), source,
           DuanParameters::forVertexCount(graph->vertex_count())) {}

template <PriorityQueue Q>
Duan<Q>::Duan(std::shared_ptr<const Graph> graph, Q queue, int source, DuanParameters parameters)
    : graph_(std::move(graph)),
      source_(source),
      parameters_(parameters),
      levels_(duan_detail::levelsFor(graph_->vertex_count(), parameters.t)),
      distances_(graph_->vertex_count(), INF),
      predecessors_(graph_->vertex_count(), -1),
      handles_(levels_ + 1,
               std::vector<std::optional<typename Q::Handle>>(graph_->vertex_count())),
      touched_(levels_ + 1),
      batches_(levels_ + 1),
      prepends_(levels_ + 1),
      base_epoch_(graph_->vertex_count(), 0) {
  const std::size_t vertex_count = static_cast<std::size_t>(graph_->vertex_count());

  if (source < 0 || static_cast<std::size_t>(source) >= vertex_count) {
    throw std::out_of_range("Invalid source vertex");
  }
  if (parameters.k < 1 || parameters.t < 1) {
    throw std::invalid_argument("Duan parameters k and t must be at least 1");
  }

  queue.clear();
  queues_.assign(levels_ + 1, queue);
}

template <PriorityQueue Q>
Duan<Q>::Duan(Graph graph, Q queue, int source)
    : Duan(std::make_shared<const Graph>(std::move(graph)), std::move(queue), source) {}

template <PriorityQueue Q>
void Duan<Q>::reset() {
  // Every call clears its own level on exit, so the queues and handles are already empty.
  std::fill(distances_.begin(), distances_.end(), INF);
  std::fill(predecessors_.begin(), predecessors_.end(), -1);
  completed_.clear();
  finished_ = false;
}

template <PriorityQueue Q>
bool Duan<Q>::step() {
  if (finished()) {
    return false;
  }

  runFast();
  return true;
}

template <PriorityQueue Q>
void Duan<Q>::run() {
  while (step()) {
  }
}

template <PriorityQueue Q>
void Duan<Q>::runFast() {
  reset();

  distances_[source_] = 0.0;
  const int sources[] = {source_};
  bmssp(levels_, INF, sources);

  finished_ = true;
}

template <PriorityQueue Q>
const std::vector<double>& Duan<Q>::distances() const noexcept {
  return distances_;
}

template <PriorityQueue Q>
const std::vector<int>& Duan<Q>::predecessors() const noexcept {
  return predecessors_;
}

template <PriorityQueue Q>
DuanParameters Duan<Q>::parameters() const noexcept {
  return parameters_;
}

template <PriorityQueue Q>
int Duan<Q>::levels() const noexcept {
  return levels_;
}

template <PriorityQueue Q>
bool Duan<Q>::finished() const noexcept {
  return finished_;
}

// Completes every vertex whose shortest path runs through `sources` and is shorter than `bound`,
// or stops early once the budget is used. Returns B' <= bound: every vertex appended to
// `completed_` is below B', and so is nothing left incomplete.
template <PriorityQueue Q>
double Duan<Q>::bmssp(int level, double bound, std::span<const int> sources) {
  if (level == 0) {
    return baseCase(bound, sources);
  }

  // FindPivots goes here. Without it, every source is a pivot (P = S, W = S).
  for (const int x : sources) {
    insert(level, x, distances_[x]);
  }

  const std::size_t batch_size =
      duan_detail::pow2(static_cast<long long>(level - 1) * parameters_.t);
  const std::size_t limit = budget(level);
  const std::size_t start = completed_.size();

  auto& batch = batches_[level];
  auto& prepend = prepends_[level];
  double result = bound;

  while (completed_.size() - start < limit) {
    dropStale(level);
    if (queues_[level].empty()) {
      result = bound;
      break;
    }

    const double batch_bound = pull(level, batch_size, bound);
    const std::size_t mark = completed_.size();
    const double reached = bmssp(level - 1, batch_bound, batch);
    result = std::min(reached, bound);

    prepend.clear();
    for (std::size_t i = mark; i < completed_.size(); ++i) {
      const int u = completed_[i];
      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        const double candidate = distances_[u] + edge.weight;

        // `<=` re-routes vertices that a lower level already improved (Remark 3.4).
        if (candidate > distances_[v]) {
          continue;
        }
        if (candidate < distances_[v]) {
          distances_[v] = candidate;
          predecessors_[v] = u;
        }

        if (candidate >= batch_bound && candidate < bound) {
          insert(level, v, candidate);
        } else if (candidate >= reached && candidate < batch_bound) {
          prepend.push_back(v);
        }
      }
    }

    // Batch sources the child left incomplete are still below everything in D.
    for (const int x : batch) {
      if (distances_[x] >= reached && distances_[x] < batch_bound) {
        prepend.push_back(x);
      }
    }
    for (const int v : prepend) {
      if (distances_[v] >= reached) {
        insert(level, v, distances_[v]);
      }
    }
  }

  clearLevel(level);
  return result;
}

// Bounded multi-source Dijkstra. Pops at least k + 1 vertices (fewer if the heap runs dry), and
// keeps popping while the next key equals the last one, so the returned bound is strictly above
// every completed vertex.
template <PriorityQueue Q>
double Duan<Q>::baseCase(double bound, std::span<const int> sources) {
  ++epoch_;
  auto& queue = queues_[0];

  for (const int x : sources) {
    insert(0, x, distances_[x]);
  }

  const std::size_t limit = static_cast<std::size_t>(parameters_.k) + 1;
  std::size_t popped = 0;
  double last = -INF;
  double result = bound;

  while (!queue.empty()) {
    if (popped >= limit && queue.top().priority != last) {
      result = queue.top().priority;
      break;
    }

    const QueueEntry entry = queue.pop();
    const int u = static_cast<int>(entry.nodeId);
    handles_[0][u].reset();

    base_epoch_[u] = epoch_;
    completed_.push_back(u);
    ++popped;
    last = entry.priority;

    for (const Edge& edge : graph_->neighbors(u)) {
      const int v = edge.to;
      const double candidate = distances_[u] + edge.weight;

      if (base_epoch_[v] == epoch_ || candidate > distances_[v] || candidate >= bound) {
        continue;
      }
      if (candidate < distances_[v]) {
        distances_[v] = candidate;
        predecessors_[v] = u;
      }
      insert(0, v, candidate);
    }
  }

  clearLevel(0);
  return result;
}

// Moves the `count` smallest keys of D into the level's batch, extended over keys equal to the
// last one taken. Returns the smallest key left in D, or `bound` if D is empty.
template <PriorityQueue Q>
double Duan<Q>::pull(int level, std::size_t count, double bound) {
  auto& queue = queues_[level];
  auto& batch = batches_[level];
  batch.clear();
  double last = -INF;

  while (true) {
    dropStale(level);
    if (queue.empty()) {
      return bound;
    }
    if (batch.size() >= count && queue.top().priority != last) {
      return queue.top().priority;
    }

    const QueueEntry entry = queue.pop();
    handles_[level][entry.nodeId].reset();
    batch.push_back(static_cast<int>(entry.nodeId));
    last = entry.priority;
  }
}

// D keeps the smaller key: the new key is never above the stored one (stored >= current distance).
template <PriorityQueue Q>
void Duan<Q>::insert(int level, int vertex, double key) {
  auto& handle = handles_[level][vertex];
  if (handle.has_value()) {
    queues_[level].decreaseKey(*handle, key);
  } else {
    handle = queues_[level].push(QueueEntry{static_cast<std::size_t>(vertex), key});
    touched_[level].push_back(vertex);
  }
}

// An entry whose key is above the vertex's distance was improved by a lower level. After the
// caller's relaxation pass, such a vertex is already complete, so the entry is dropped.
template <PriorityQueue Q>
void Duan<Q>::dropStale(int level) {
  auto& queue = queues_[level];
  while (!queue.empty() && queue.top().priority > distances_[queue.top().nodeId]) {
    handles_[level][queue.pop().nodeId].reset();
  }
}

template <PriorityQueue Q>
void Duan<Q>::clearLevel(int level) {
  queues_[level].clear();
  for (const int v : touched_[level]) {
    handles_[level][v].reset();
  }
  touched_[level].clear();
}

// A call at level l stops after completing k * 2^(l * t) vertices.
template <PriorityQueue Q>
std::size_t Duan<Q>::budget(int level) const noexcept {
  const std::size_t scale = duan_detail::pow2(static_cast<long long>(level) * parameters_.t);
  const std::size_t k = static_cast<std::size_t>(parameters_.k);
  constexpr std::size_t kMax = std::numeric_limits<std::size_t>::max();
  return scale > kMax / k ? kMax : scale * k;
}

}  // namespace sp
