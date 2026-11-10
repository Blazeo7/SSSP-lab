
#pragma once

namespace sp {

enum class DijkstraAction {
  SourceInitialized,
  VertexExtracted,
  EdgeExamined,
  EdgeRelaxed,
  EdgeNotRelaxed,
  VertexSettled,
  AlgorithmFinished
};

struct DijkstraCommand {
  DijkstraAction action;

  int vertex{-1};
  int other_vertex{-1};

  double edge_weight{0.0};

  double old_distance{0.0};
  double new_distance{0.0};
};

}  // namespace sp
