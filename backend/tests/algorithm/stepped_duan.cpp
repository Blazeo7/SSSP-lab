#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "application/algorithms/AlgorithmFactory.hpp"
#include "application/graphs/GraphGenerator.hpp"
#include "domain/algorithms/duan/Duan.hpp"
#include "domain/algorithms/duan/SteppedDuan.hpp"
#include "domain/commands/CommandSink.hpp"
#include "domain/commands/DuanCommand.hpp"
#include "domain/graph/Graph.hpp"
#include "domain/priority_queue/BoostBinaryHeap.hpp"
#include "domain/priority_queue/BoostFibonacciHeap.hpp"
#include "domain/priority_queue/CustomBinaryHeap.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace {

using Queue = sp::BoostBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>;
using Sink = sp::VectorCommandSink<sp::DuanCommand>;
constexpr double INF = std::numeric_limits<double>::infinity();

// Replays a trace the way the UI does and checks it against the algorithm's result:
// - it starts with AlgorithmStarted and ends with AlgorithmFinished;
// - calls nest properly (each CallFinished closes the latest CallStarted of the same level);
// - every pulled vertex had a key below the batch bound, which is at most the call's bound;
// - replaying EdgeRelaxed reproduces the final distances and predecessors;
// - every reachable vertex is completed exactly once.
void expect_consistent_trace(const std::vector<sp::DuanCommand>& trace,
                             const std::vector<double>& distances,
                             const std::vector<int>& predecessors,
                             int source) {
  ASSERT_GE(trace.size(), 2u);
  EXPECT_EQ(trace.front().action, sp::DuanAction::AlgorithmStarted);
  EXPECT_EQ(trace.back().action, sp::DuanAction::AlgorithmFinished);

  const std::size_t n = distances.size();
  std::vector<double> dist(n, INF);
  std::vector<int> pred(n, -1);
  std::vector<int> completions(n, 0);
  dist[source] = 0.0;

  struct Frame {
    int level;
    double bound;
    std::map<int, double> queue;
  };
  std::vector<Frame> stack;

  for (const auto& c : trace) {
    switch (c.action) {
      case sp::DuanAction::CallStarted:
        if (!stack.empty()) {
          EXPECT_EQ(c.level, stack.back().level - 1);
          EXPECT_LE(c.bound, stack.back().bound);
        }
        stack.push_back({c.level, c.bound, {}});
        break;
      case sp::DuanAction::CallFinished:
        ASSERT_FALSE(stack.empty());
        EXPECT_EQ(c.level, stack.back().level);
        EXPECT_LE(c.bound, stack.back().bound);
        stack.pop_back();
        break;
      case sp::DuanAction::EdgeRelaxed:
        EXPECT_EQ(dist[c.other_vertex], c.old_distance);
        EXPECT_LT(c.new_distance, c.old_distance);
        dist[c.other_vertex] = c.new_distance;
        pred[c.other_vertex] = c.vertex;
        break;
      case sp::DuanAction::QueueInserted:
        ASSERT_FALSE(stack.empty());
        stack.back().queue[c.vertex] = c.new_distance;
        break;
      case sp::DuanAction::QueuePrepended:
        ASSERT_FALSE(stack.empty());
        ASSERT_EQ(c.vertices.size(), c.keys.size());
        for (std::size_t i = 0; i < c.vertices.size(); ++i) {
          stack.back().queue[c.vertices[i]] = c.keys[i];
        }
        break;
      case sp::DuanAction::QueuePulled:
        ASSERT_FALSE(stack.empty());
        EXPECT_LE(c.bound, stack.back().bound);
        for (const int v : c.vertices) {
          ASSERT_TRUE(stack.back().queue.contains(v)) << "pulled " << v << " not in D";
          EXPECT_LT(stack.back().queue[v], c.bound);
          stack.back().queue.erase(v);
        }
        break;
      case sp::DuanAction::VertexExtracted:
        ++completions[c.vertex];
        break;
      case sp::DuanAction::VerticesCompleted:
        for (const int v : c.vertices) {
          ++completions[v];
        }
        break;
      default:
        break;
    }
  }
  EXPECT_TRUE(stack.empty());

  for (std::size_t v = 0; v < n; ++v) {
    EXPECT_EQ(dist[v], distances[v]) << "vertex " << v;
    EXPECT_EQ(pred[v], predecessors[v]) << "vertex " << v;
    EXPECT_EQ(completions[v], std::isinf(distances[v]) ? 0 : 1) << "vertex " << v;
  }
}

TEST(SteppedDuanTest, LinearGraph) {
  sp::Graph graph(4, false);
  graph.add_edge(0, 1, 4.0);
  graph.add_edge(1, 2, 1.0);
  graph.add_edge(0, 2, 10.0);
  graph.add_edge(2, 3, 2.0);

  std::vector<sp::DuanCommand> trace;
  sp::SteppedDuan<Queue, Sink> algorithm(sp::finalized(std::move(graph)), Queue{}, Sink{trace}, 0,
                                         {2, 1});
  algorithm.run();

  EXPECT_EQ(algorithm.distances(), (std::vector<double>{0.0, 4.0, 5.0, 7.0}));
  EXPECT_EQ(algorithm.predecessors(), (std::vector<int>{-1, 0, 1, 2}));
  EXPECT_TRUE(algorithm.finished());
  EXPECT_EQ(trace.front().parameters.k, 2);
  EXPECT_EQ(trace.front().level, algorithm.levels());
  expect_consistent_trace(trace, algorithm.distances(), algorithm.predecessors(), 0);
}

TEST(SteppedDuanTest, StepRunsToCompletionOnce) {
  sp::Graph graph(2, true);
  graph.add_edge(0, 1, 1.0);

  std::vector<sp::DuanCommand> trace;
  sp::SteppedDuan<Queue, Sink> algorithm(sp::finalized(std::move(graph)), Queue{}, Sink{trace}, 0);
  EXPECT_TRUE(algorithm.step());
  EXPECT_FALSE(algorithm.step());
  EXPECT_TRUE(algorithm.finished());
}

// The readable version must compute exactly what the fast one computes, on the same sweep of
// graphs and parameters as the fast version's tests, and its trace must replay consistently.
template <typename Q>
void sweep() {
  const sp::DuanParameters settings[] = {{1, 1}, {2, 1}, {2, 2}, {3, 1}, {4, 2}};

  for (auto type : {sp::GraphGeneratorType::Random, sp::GraphGeneratorType::Grid,
                    sp::GraphGeneratorType::Complete}) {
    for (bool directed : {true, false}) {
      for (bool integer_weights : {true, false}) {
        for (std::uint64_t seed : {1u, 2u, 3u}) {
          sp::GeneratorConfig config;
          config.type = type;
          config.vertex_count = type == sp::GraphGeneratorType::Complete ? 25 : 120;
          config.average_degree = 3.0;
          config.directed = directed;
          config.connected = seed != 3;
          config.integer_weights = integer_weights;
          config.min_weight = integer_weights ? 0.0 : 0.5;
          config.max_weight = integer_weights ? 3.0 : 100.0;
          config.seed = seed;
          const auto graph = std::make_shared<const sp::Graph>(
              sp::buildGraph(sp::GraphGenerator::generate(config)));

          for (const auto& parameters : settings) {
            SCOPED_TRACE(std::string(sp::GraphGenerator::toId(type)) +
                         (directed ? " directed" : " undirected") +
                         (integer_weights ? " int" : " float") + " seed " +
                         std::to_string(seed) + " k=" + std::to_string(parameters.k) +
                         " t=" + std::to_string(parameters.t));

            sp::Duan<Q> fast(graph, Q{}, 0, parameters);
            fast.runFast();

            std::vector<sp::DuanCommand> trace;
            sp::SteppedDuan<Q, Sink> stepped(graph, Q{}, Sink{trace}, 0, parameters);
            stepped.run();

            EXPECT_EQ(stepped.distances(), fast.distances());
            expect_consistent_trace(trace, stepped.distances(), stepped.predecessors(), 0);
          }
        }
      }
    }
  }
}

TEST(SteppedDuanTest, MatchesFastDuanWithBoostBinaryHeap) {
  sweep<Queue>();
}

TEST(SteppedDuanTest, MatchesFastDuanWithBoostFibonacciHeap) {
  sweep<sp::BoostFibonacciHeap<sp::QueueEntry, sp::QueueEntryCompare>>();
}

TEST(SteppedDuanTest, MatchesFastDuanWithCustomBinaryHeap) {
  sweep<sp::CustomBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>>();
}

}  // namespace
