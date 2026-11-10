#include "domain/graph/Graph.hpp"

int main() {
  sp::Graph graph(3);
  graph.add_edge(0, 1, 1.5);
  graph.add_edge(1, 2, 2.0);
  return 0;
}
