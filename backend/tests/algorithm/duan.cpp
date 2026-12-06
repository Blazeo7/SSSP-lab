#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "application/algorithms/AlgorithmFactory.hpp"
#include "application/graphs/GraphGenerator.hpp"
#include "domain/algorithms/dijkstra/Dijkstra.hpp"
#include "domain/algorithms/duan/Duan.hpp"
#include "domain/graph/Graph.hpp"
#include "domain/priority_queue/BoostBinaryHeap.hpp"
#include "domain/priority_queue/BoostFibonacciHeap.hpp"
#include "domain/priority_queue/CustomBinaryHeap.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace {

using Queue = sp::BoostBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>;
constexpr double INF = std::numeric_limits<double>::infinity();

void expect_close(const std::vector<double>& actual,
                  const std::vector<double>& expected,
                  double tolerance = 1e-9) {
  ASSERT_EQ(actual.size(), expected.size());
  for (std::size_t i = 0; i < actual.size(); ++i) {
    if (std::isinf(expected[i])) {
      EXPECT_TRUE(std::isinf(actual[i])) << "vertex " << i;
      continue;
    }
    EXPECT_NEAR(actual[i], expected[i], tolerance) << "vertex " << i;
  }
}

// Every predecessor edge exists and is tight, and following predecessors reaches the source.
void expect_shortest_path_tree(const sp::Graph& graph,
                               const std::vector<double>& distances,
                               const std::vector<int>& predecessors,
                               int source) {
  const int n = graph.vertex_count();
  for (int v = 0; v < n; ++v) {
    if (v == source || std::isinf(distances[v])) {
      EXPECT_EQ(predecessors[v], -1) << "vertex " << v;
      continue;
    }

    const int u = predecessors[v];
    ASSERT_GE(u, 0) << "vertex " << v;
    std::optional<double> weight;
    for (const sp::Edge& edge : graph.neighbors(u)) {
      if (edge.to == v && (!weight || edge.weight < *weight)) {
        weight = edge.weight;
      }
    }
    ASSERT_TRUE(weight.has_value()) << "no edge " << u << " -> " << v;
    EXPECT_NEAR(distances[u] + *weight, distances[v], 1e-9) << "vertex " << v;

    int steps = 0;
    for (int w = v; w != source; w = predecessors[w]) {
      ASSERT_GE(w, 0) << "predecessors of " << v << " do not reach the source";
      ASSERT_LE(++steps, n) << "predecessor cycle through " << v;
    }
  }
}

template <typename Q>
void expect_matches_dijkstra(const sp::GraphConfig& config,
                             std::optional<sp::DuanParameters> parameters,
                             const std::string& label) {
  SCOPED_TRACE(label);
  auto graph = std::make_shared<const sp::Graph>(sp::buildGraph(config));

  sp::Dijkstra<Q> reference(graph, Q{}, sp::NullCommandSink{}, 0);
  reference.runFast();

  auto duan = parameters ? sp::Duan<Q>(graph, Q{}, 0, *parameters) : sp::Duan<Q>(graph, Q{}, 0);
  duan.runFast();

  expect_close(duan.distances(), reference.distances());
  expect_shortest_path_tree(*graph, duan.distances(), duan.predecessors(), 0);
}

TEST(DuanTest, LinearGraph) {
  sp::Graph graph(4, false);
  graph.add_edge(0, 1, 4.0);
  graph.add_edge(1, 2, 1.0);
  graph.add_edge(0, 2, 10.0);
  graph.add_edge(2, 3, 2.0);

  sp::Duan<Queue> algorithm(std::move(graph), Queue{}, 0);
  algorithm.run();

  expect_close(algorithm.distances(), {0.0, 4.0, 5.0, 7.0});
  EXPECT_EQ(algorithm.predecessors()[1], 0);
  EXPECT_EQ(algorithm.predecessors()[2], 1);
  EXPECT_EQ(algorithm.predecessors()[3], 2);
  EXPECT_TRUE(algorithm.finished());
}

TEST(DuanTest, DisconnectedGraph) {
  sp::Graph graph(4, false);
  graph.add_edge(0, 1, 2.0);
  graph.add_edge(2, 3, 3.0);

  sp::Duan<Queue> algorithm(std::move(graph), Queue{}, 0);
  algorithm.run();

  expect_close(algorithm.distances(), {0.0, 2.0, INF, INF});
  EXPECT_EQ(algorithm.predecessors()[2], -1);
}

TEST(DuanTest, SingleVertex) {
  sp::Duan<Queue> algorithm(sp::Graph(1), Queue{}, 0);
  algorithm.run();

  EXPECT_EQ(algorithm.levels(), 0);
  expect_close(algorithm.distances(), {0.0});
}

TEST(DuanTest, ZeroWeightCycleKeepsPredecessorsAcyclic) {
  sp::Graph graph(4, true);
  graph.add_edge(0, 1, 0.0);
  graph.add_edge(1, 2, 0.0);
  graph.add_edge(2, 1, 0.0);
  graph.add_edge(2, 3, 0.0);
  graph.add_edge(3, 0, 0.0);

  sp::Duan<Queue> algorithm(graph, Queue{}, 0);
  algorithm.run();

  expect_close(algorithm.distances(), {0.0, 0.0, 0.0, 0.0});
  expect_shortest_path_tree(graph, algorithm.distances(), algorithm.predecessors(), 0);
}

TEST(DuanTest, StepRunsToCompletionOnce) {
  sp::Graph graph(2, true);
  graph.add_edge(0, 1, 1.0);

  sp::Duan<Queue> algorithm(std::move(graph), Queue{}, 0);
  EXPECT_TRUE(algorithm.step());
  EXPECT_TRUE(algorithm.finished());
  EXPECT_FALSE(algorithm.step());
}

TEST(DuanTest, DefaultParametersFollowLogN) {
  // log2(2^20) = 20: k = floor(20^(1/3)) = 2, t = floor(20^(2/3)) = 7.
  const auto parameters = sp::DuanParameters::forVertexCount(1 << 20);
  EXPECT_EQ(parameters.k, 2);
  EXPECT_EQ(parameters.t, 7);
  EXPECT_EQ(sp::DuanParameters::forVertexCount(1).k, 1);
  EXPECT_EQ(sp::DuanParameters::forVertexCount(1).t, 1);
}

TEST(DuanTest, RepeatedRunsGiveTheSameResult) {
  sp::GeneratorConfig config;
  config.vertex_count = 300;
  config.seed = 3;
  auto graph = std::make_shared<const sp::Graph>(
      sp::buildGraph(sp::GraphGenerator::generate(config)));

  sp::Duan<Queue> algorithm(graph, Queue{}, 0, {2, 1});
  algorithm.runFast();
  const auto first = algorithm.distances();
  algorithm.runFast();

  expect_close(algorithm.distances(), first);
}

// Small k and t force several levels, early stops and FindPivots overflows on small graphs.
template <typename Q>
void sweep() {
  // k = 1 makes every source with an edge a pivot; larger k drops sources in FindPivots.
  const std::optional<sp::DuanParameters> settings[] = {
      std::nullopt,
      sp::DuanParameters{1, 1},
      sp::DuanParameters{2, 1},
      sp::DuanParameters{2, 2},
      sp::DuanParameters{3, 1},
      sp::DuanParameters{4, 2},
  };

  for (auto type : {sp::GraphGeneratorType::Random, sp::GraphGeneratorType::Grid,
                    sp::GraphGeneratorType::Complete}) {
    for (bool directed : {true, false}) {
      for (bool integer_weights : {true, false}) {
        for (std::uint64_t seed : {1u, 2u, 3u}) {
          sp::GeneratorConfig config;
          config.type = type;
          config.vertex_count = type == sp::GraphGeneratorType::Complete ? 40 : 400;
          config.average_degree = 3.0;
          config.directed = directed;
          config.connected = seed != 3;
          config.integer_weights = integer_weights;
          // Narrow integer weights (including 0) make many equal distances.
          config.min_weight = integer_weights ? 0.0 : 0.5;
          config.max_weight = integer_weights ? 3.0 : 100.0;
          config.seed = seed;
          const auto graph = sp::GraphGenerator::generate(config);

          for (const auto& parameters : settings) {
            std::string label = std::string(sp::GraphGenerator::toId(type)) +
                                (directed ? " directed" : " undirected") +
                                (integer_weights ? " int" : " float") + " seed " +
                                std::to_string(seed);
            label += parameters ? " k=" + std::to_string(parameters->k) +
                                      " t=" + std::to_string(parameters->t)
                                : " default";
            expect_matches_dijkstra<Q>(graph, parameters, label);
          }
        }
      }
    }
  }
}

TEST(DuanTest, MatchesDijkstraWithBoostBinaryHeap) {
  sweep<Queue>();
}

TEST(DuanTest, MatchesDijkstraWithBoostFibonacciHeap) {
  sweep<sp::BoostFibonacciHeap<sp::QueueEntry, sp::QueueEntryCompare>>();
}

TEST(DuanTest, MatchesDijkstraWithCustomBinaryHeap) {
  sweep<sp::CustomBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>>();
}

}  // namespace
