#pragma once

#include <vector>

#include "domain/algorithms/duan/DuanParameters.hpp"

namespace sp {

// One visualizable step of Duan et al. (BMSSP). `level` is the recursion level of the call that
// emits it; level 0 is the base case (a bounded Dijkstra), whose heap counts as its D.
enum class DuanAction {
  AlgorithmStarted,   // parameters, level = top level L
  CallStarted,        // level, bound B, vertices = sources S
  PivotRound,         // level, round (1..k), vertices = vertices relaxed in this round
  EdgeRelaxed,        // level, vertex -> other_vertex, edge_weight, old/new distance of the target
  PivotsChosen,       // level, vertices = pivots P, others = reached set W, overflow = |W| > k|S|
  QueueInserted,      // level, vertex, new_distance = its key in D
  QueuePrepended,     // level, vertices with keys
  QueuePulled,        // level, vertices = batch S_i, bound = B_i (every key left in D is >= B_i)
  VertexExtracted,    // base case pops vertex (now complete), new_distance = its distance
  VerticesCompleted,  // level, vertices of W below B' that FindPivots completed (added to U)
  CallFinished,       // level, bound = B' (<= B), vertices = U, everything the call completed
  AlgorithmFinished
};

struct DuanCommand {
  DuanAction action;

  int level{0};
  int vertex{-1};
  int other_vertex{-1};
  double edge_weight{0.0};
  double old_distance{0.0};
  double new_distance{0.0};
  double bound{0.0};
  int round{0};
  bool overflow{false};
  DuanParameters parameters{0, 0};

  std::vector<int> vertices{};
  std::vector<int> others{};
  std::vector<double> keys{};
};

}  // namespace sp
