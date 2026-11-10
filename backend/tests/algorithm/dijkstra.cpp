#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

#include "domain/algorithms/dijkstra/Dijkstra.hpp"
#include "domain/graph/Graph.hpp"
#include "domain/priority_queue/BoostBinaryHeap.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace {

using Queue = sp::BoostBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>;

void expect_close(const std::vector<double>& actual,
                  const std::vector<double>& expected,
                  double tolerance = 1e-9) {
  ASSERT_EQ(actual.size(), expected.size());
  for (std::size_t i = 0; i < actual.size(); ++i) {
    const double a = actual[i];
    const double e = expected[i];

    if (std::isinf(e)) {
      EXPECT_TRUE(std::isinf(a));
      continue;
    }

    EXPECT_NEAR(a, e, tolerance);
  }
}

TEST(DijkstraTest, LinearGraph) {
  sp::Graph graph(4, false);
  graph.add_edge(0, 1, 4.0);
  graph.add_edge(1, 2, 1.0);
  graph.add_edge(0, 2, 10.0);
  graph.add_edge(2, 3, 2.0);

  sp::Dijkstra<Queue> algorithm(std::move(graph), Queue{}, sp::NullCommandSink{}, 0);
  algorithm.run();

  const std::vector<double> expected{0.0, 4.0, 5.0, 7.0};
  expect_close(algorithm.distances(), expected);
  EXPECT_EQ(algorithm.predecessors()[1], 0);
  EXPECT_EQ(algorithm.predecessors()[2], 1);
  EXPECT_EQ(algorithm.predecessors()[3], 2);
  EXPECT_TRUE(algorithm.finished());
}

TEST(DijkstraTest, DisconnectedGraph) {
  sp::Graph graph(4, false);
  graph.add_edge(0, 1, 2.0);
  graph.add_edge(2, 3, 3.0);

  sp::Dijkstra<Queue> algorithm(std::move(graph), Queue{}, sp::NullCommandSink{}, 0);
  algorithm.run();

  const std::vector<double> expected{0.0, 2.0, std::numeric_limits<double>::infinity(),
                                     std::numeric_limits<double>::infinity()};
  expect_close(algorithm.distances(), expected);
  EXPECT_TRUE(algorithm.finished());
}

TEST(DijkstraTest, DirectedGraph) {
  sp::Graph graph(3, true);
  graph.add_edge(0, 1, 5.0);
  graph.add_edge(0, 2, 2.0);
  graph.add_edge(1, 2, 1.0);

  sp::Dijkstra<Queue> algorithm(std::move(graph), Queue{}, sp::NullCommandSink{}, 0);
  algorithm.run();

  const std::vector<double> expected{0.0, 5.0, 2.0};
  expect_close(algorithm.distances(), expected);
  EXPECT_EQ(algorithm.predecessors()[2], 0);
  EXPECT_TRUE(algorithm.finished());
}

}  // namespace
