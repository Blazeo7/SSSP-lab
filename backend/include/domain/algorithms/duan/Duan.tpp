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
      reached_(levels_ + 1),
      complete_(graph_->vertex_count(), false),
      in_reached_(graph_->vertex_count(), 0),
      marks_(graph_->vertex_count(), 0) {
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
  std::fill(complete_.begin(), complete_.end(), false);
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

  findPivots(level, bound, sources);
  for (const int x : pivots_) {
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
    dropCompleted(level);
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

  // U <- U + {x in W : d[x] < B'}: FindPivots completed the short trees of non-pivot sources.
  const std::uint64_t in_u = ++epoch_;
  for (std::size_t i = start; i < completed_.size(); ++i) {
    marks_[completed_[i]] = in_u;
  }
  for (const int x : reached_[level]) {
    if (distances_[x] < result && marks_[x] != in_u) {
      marks_[x] = in_u;
      complete(x);
    }
  }

  clearLevel(level);
  return result;
}

// Runs k Bellman-Ford rounds from `sources` below `bound` and collects the reached set W. If W
// grows beyond k * |S|, every source stays a pivot. Otherwise the pivots are the sources from
// which at least k vertices of W are reachable over tight edges; the other sources have all
// their dependants completed by these rounds.
//
// Ties: tight edges form a DAG, not the paper's forest, so a vertex may count towards several
// sources. That can only add pivots, never miss one an incomplete vertex depends on.
template <PriorityQueue Q>
void Duan<Q>::findPivots(int level, double bound, std::span<const int> sources) {
  auto& reached = reached_[level];
  reached.clear();
  pivots_.clear();

  const std::uint64_t in_reached = ++epoch_;
  for (const int x : sources) {
    in_reached_[x] = in_reached;
    reached.push_back(x);
  }

  const std::size_t k = static_cast<std::size_t>(parameters_.k);
  const std::size_t limit = k * sources.size();

  round_previous_.assign(sources.begin(), sources.end());
  for (std::size_t round = 0; round < k && !round_previous_.empty(); ++round) {
    const std::uint64_t in_round = ++epoch_;
    round_current_.clear();

    for (const int u : round_previous_) {
      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        const double candidate = distances_[u] + edge.weight;

        if (candidate > distances_[v]) {
          continue;
        }
        if (candidate < distances_[v]) {
          distances_[v] = candidate;
          predecessors_[v] = u;
        }
        if (candidate >= bound) {
          continue;
        }

        // A vertex improved again in a later round must relax its edges again, so the rounds
        // deduplicate separately from W.
        if (marks_[v] != in_round) {
          marks_[v] = in_round;
          round_current_.push_back(v);
        }
        if (in_reached_[v] != in_reached) {
          in_reached_[v] = in_reached;
          reached.push_back(v);
        }
      }
    }

    if (reached.size() > limit) {
      pivots_.assign(sources.begin(), sources.end());
      return;
    }
    std::swap(round_previous_, round_current_);
  }

  // A depth-first search per source over tight edges inside W, stopped after k vertices.
  for (const int root : sources) {
    const std::uint64_t visited = ++epoch_;
    marks_[root] = visited;
    stack_.assign(1, root);
    std::size_t count = 0;

    while (!stack_.empty() && count < k) {
      const int u = stack_.back();
      stack_.pop_back();
      ++count;

      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        if (in_reached_[v] == in_reached && marks_[v] != visited &&
            distances_[u] + edge.weight == distances_[v]) {
          marks_[v] = visited;
          stack_.push_back(v);
        }
      }
    }

    if (count >= k) {
      pivots_.push_back(root);
    }
  }
}

// Bounded multi-source Dijkstra. Pops at least k + 1 vertices (fewer if the heap runs dry), and
// keeps popping while the next key equals the last one, so the returned bound is strictly above
// every completed vertex.
template <PriorityQueue Q>
double Duan<Q>::baseCase(double bound, std::span<const int> sources) {
  const std::uint64_t popped_here = ++epoch_;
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

    marks_[u] = popped_here;
    complete(u);
    ++popped;
    last = entry.priority;

    for (const Edge& edge : graph_->neighbors(u)) {
      const int v = edge.to;
      const double candidate = distances_[u] + edge.weight;

      if (marks_[v] == popped_here || candidate > distances_[v] || candidate >= bound) {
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
    dropCompleted(level);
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

template <PriorityQueue Q>
void Duan<Q>::complete(int vertex) {
  completed_.push_back(vertex);
  complete_[vertex] = true;
}

// Entries of vertices that are already complete are dropped instead of being pulled again. Such a
// vertex was completed inside this call after it entered D, so this level has relaxed its edges.
// Other entries keep their key even if a lower level lowered the distance since, as in the paper.
template <PriorityQueue Q>
void Duan<Q>::dropCompleted(int level) {
  auto& queue = queues_[level];
  while (!queue.empty() && complete_[queue.top().nodeId]) {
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
