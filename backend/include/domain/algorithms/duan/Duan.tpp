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
      vertices_(graph_->vertex_count()),
      distances_(graph_->vertex_count(), INF),
      predecessors_(graph_->vertex_count(), -1),
      batch_queues_(static_cast<std::size_t>(levels_), BatchQueue(graph_->vertex_count())),
      base_queue_(std::move(queue)),
      base_handles_(graph_->vertex_count()),
      batches_(levels_ + 1),
      prepends_(levels_ + 1),
      reached_(levels_ + 1),
      complete_(graph_->vertex_count(), false) {
  const std::size_t vertex_count = static_cast<std::size_t>(graph_->vertex_count());

  if (source < 0 || static_cast<std::size_t>(source) >= vertex_count) {
    throw std::out_of_range("Invalid source vertex");
  }
  if (parameters.k < 1 || parameters.t < 1) {
    throw std::invalid_argument("Duan parameters k and t must be at least 1");
  }

  base_queue_.clear();
}

template <PriorityQueue Q>
Duan<Q>::Duan(Graph graph, Q queue, int source)
    : Duan(std::make_shared<const Graph>(std::move(graph)), std::move(queue), source) {}

template <PriorityQueue Q>
void Duan<Q>::reset() {
  // Every call empties its own queue on exit, so the queues and handles are already empty.
  std::fill(vertices_.begin(), vertices_.end(), Vertex{});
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

  vertices_[source_].distance = 0.0;
  const int sources[] = {source_};
  bmssp(levels_, INF, sources);

  for (std::size_t v = 0; v < vertices_.size(); ++v) {
    distances_[v] = vertices_[v].distance;
    predecessors_[v] = vertices_[v].predecessor;
  }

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

  auto& queue = batch_queues_[level - 1];
  queue.reset(duan_detail::pow2(static_cast<long long>(level - 1) * parameters_.t), bound);

  findPivots(level, bound, sources);
  for (const int x : pivots_) {
    queue.insert(x, vertices_[x].distance);
  }

  const std::size_t limit = budget(level);
  const std::size_t start = completed_.size();

  auto& batch = batches_[level];
  auto& prepend = prepends_[level];
  double result = bound;

  while (completed_.size() - start < limit && !queue.empty()) {
    const double batch_bound = queue.pull(batch);
    // Completed vertices stay in upper levels' D (erasing them from every level on completion
    // costs L cache misses each); they are dropped here instead. An empty batch is done.
    std::erase_if(batch, [this](int v) { return complete_[v]; });
    if (batch.empty()) {
      result = std::min(batch_bound, bound);
      continue;
    }
    const std::size_t mark = completed_.size();
    const double reached = bmssp(level - 1, batch_bound, batch);
    result = std::min(reached, bound);

    prepend.clear();
    for (std::size_t i = mark; i < completed_.size(); ++i) {
      const int u = completed_[i];
      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        const double candidate = vertices_[u].distance + edge.weight;

        // `<=` re-routes vertices that a lower level already improved (Remark 3.4).
        if (candidate > vertices_[v].distance) {
          continue;
        }
        if (candidate < vertices_[v].distance) {
          vertices_[v].distance = candidate;
          vertices_[v].predecessor = u;
        }

        if (candidate >= batch_bound && candidate < bound) {
          queue.insert(v, candidate);
        } else if (candidate >= reached && candidate < batch_bound) {
          prepend.push_back(v);
        }
      }
    }

    // Batch sources the child left incomplete are still below everything in D.
    for (const int x : batch) {
      if (vertices_[x].distance >= reached && vertices_[x].distance < batch_bound) {
        prepend.push_back(x);
      }
    }
    prepend_entries_.clear();
    for (const int v : prepend) {
      if (vertices_[v].distance >= reached) {
        prepend_entries_.push_back({v, vertices_[v].distance});
      }
    }
    queue.batchPrepend(prepend_entries_);
  }

  // U <- U + {x in W : d[x] < B'}: FindPivots completed the short trees of non-pivot sources. A
  // vertex already complete is in this U, or was completed (and its edges relaxed) before this
  // call; checking the flag avoids re-marking all of U on every level.
  for (const int x : reached_[level]) {
    if (vertices_[x].distance < result && !complete_[x]) {
      complete(x);
    }
  }

  queue.clear();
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
    vertices_[x].reached = in_reached;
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
        const double candidate = vertices_[u].distance + edge.weight;

        if (candidate > vertices_[v].distance) {
          continue;
        }
        if (candidate < vertices_[v].distance) {
          vertices_[v].distance = candidate;
          vertices_[v].predecessor = u;
        }
        if (candidate >= bound) {
          continue;
        }

        // A vertex improved again in a later round must relax its edges again, so the rounds
        // deduplicate separately from W.
        if (vertices_[v].other != in_round) {
          vertices_[v].other = in_round;
          round_current_.push_back(v);
        }
        if (vertices_[v].reached != in_reached) {
          vertices_[v].reached = in_reached;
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

  // A depth-first search per source over tight edges inside W. Vertices count when discovered,
  // so the search stops as soon as the k-th is found, without scanning any more edges (for
  // k = 2: at the root's first tight child).
  for (const int root : sources) {
    const std::uint64_t visited = ++epoch_;
    vertices_[root].other = visited;
    stack_.assign(1, root);
    std::size_t count = 1;

    while (count < k && !stack_.empty()) {
      const int u = stack_.back();
      stack_.pop_back();

      for (const Edge& edge : graph_->neighbors(u)) {
        const int v = edge.to;
        if (vertices_[v].reached == in_reached && vertices_[v].other != visited &&
            vertices_[u].distance + edge.weight == vertices_[v].distance) {
          vertices_[v].other = visited;
          stack_.push_back(v);
          if (++count >= k) {
            break;
          }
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
  auto& queue = base_queue_;

  for (const int x : sources) {
    baseInsert(x, vertices_[x].distance);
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
    base_handles_[u].reset();

    vertices_[u].other = popped_here;
    complete(u);
    ++popped;
    last = entry.priority;

    for (const Edge& edge : graph_->neighbors(u)) {
      const int v = edge.to;
      const double candidate = vertices_[u].distance + edge.weight;

      if (vertices_[v].other == popped_here || candidate > vertices_[v].distance || candidate >= bound) {
        continue;
      }
      if (candidate < vertices_[v].distance) {
        vertices_[v].distance = candidate;
        vertices_[v].predecessor = u;
      }
      baseInsert(v, candidate);
    }
  }

  queue.clear();
  for (const int v : base_touched_) {
    base_handles_[v].reset();
  }
  base_touched_.clear();
  return result;
}

// The heap keeps the smaller key: the new key is never above the stored one.
template <PriorityQueue Q>
void Duan<Q>::baseInsert(int vertex, double key) {
  auto& handle = base_handles_[vertex];
  if (handle.has_value()) {
    base_queue_.decreaseKey(*handle, key);
  } else {
    handle = base_queue_.push(QueueEntry{static_cast<std::size_t>(vertex), key});
    base_touched_.push_back(vertex);
  }
}

// A completed vertex is never pulled again: each call that still holds it in D completed it after
// it entered that D, so the call relaxes its edges from U anyway. Other entries keep their key even
// if a lower level lowered the distance since, as in the paper.
template <PriorityQueue Q>
void Duan<Q>::complete(int vertex) {
  completed_.push_back(vertex);
  complete_[vertex] = true;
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
