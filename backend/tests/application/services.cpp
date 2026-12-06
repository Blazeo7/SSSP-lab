#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <thread>
#include <variant>
#include <vector>

#include "application/algorithms/AlgorithmFactory.hpp"
#include "application/graphs/GraphGenerator.hpp"
#include "application/services/BenchmarkService.hpp"
#include "application/services/CpuTopology.hpp"
#include "application/services/SimulationService.hpp"

namespace {

TEST(GraphGeneratorTest, EdgeCountMatchesGeneratedGraph) {
  for (auto type : {sp::GraphGeneratorType::Random, sp::GraphGeneratorType::Grid,
                    sp::GraphGeneratorType::Complete}) {
    for (bool directed : {true, false}) {
      sp::GeneratorConfig config;
      config.type = type;
      config.vertex_count = 37;
      config.directed = directed;
      config.average_degree = 3.5;
      EXPECT_EQ(sp::GraphGenerator::generate(config).edges.size(),
                sp::GraphGenerator::edgeCount(config));
    }
  }
}

TEST(GraphGeneratorTest, ConnectedRandomGraphIsReachableFromZero) {
  sp::GeneratorConfig config;
  config.vertex_count = 500;
  config.average_degree = 1.0;  // sparse: only the spanning tree guarantees reachability
  config.seed = 7;

  auto algorithm = sp::AlgorithmFactory::create(
      {sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::BinaryHeap, 0},
      sp::buildGraph(sp::GraphGenerator::generate(config)));
  algorithm->runFast();

  for (double d : algorithm->distances()) {
    EXPECT_TRUE(std::isfinite(d));
  }
}

TEST(GraphGeneratorTest, SameSeedSameGraph) {
  sp::GeneratorConfig config;
  config.vertex_count = 50;
  config.integer_weights = false;
  const auto a = sp::GraphGenerator::generate(config);
  const auto b = sp::GraphGenerator::generate(config);
  ASSERT_EQ(a.edges.size(), b.edges.size());
  for (std::size_t i = 0; i < a.edges.size(); ++i) {
    EXPECT_EQ(a.edges[i].from, b.edges[i].from);
    EXPECT_EQ(a.edges[i].to, b.edges[i].to);
    EXPECT_EQ(a.edges[i].weight, b.edges[i].weight);
  }
}

TEST(SimulationServiceTest, TraceStartsWithSourceAndEndsWithFinish) {
  sp::GraphConfig graph{3, true, {{0, 1, 1.0}, {1, 2, 1.0}, {0, 2, 5.0}}};
  const auto result = sp::SimulationService{}.simulate(
      {sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::FibonacciHeap, 0}, graph);

  const auto& events = std::get<std::vector<sp::DijkstraCommand>>(result.events);
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(events.front().action, sp::DijkstraAction::SourceInitialized);
  EXPECT_EQ(events.back().action, sp::DijkstraAction::AlgorithmFinished);
  EXPECT_DOUBLE_EQ(result.distances[2], 2.0);
  EXPECT_EQ(result.predecessors[2], 1);
}

TEST(BenchmarkServiceTest, AllVariantsAgreeOnDistances) {
  sp::BenchmarkConfig config;
  config.graph.type = sp::GraphGeneratorType::Random;
  config.graph.average_degree = 6.0;
  config.graph.integer_weights = false;
  config.vertex_counts = {200, 1000};
  config.variants = {{sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::BinaryHeap},
                     {sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::FibonacciHeap},
                     {sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::CustomBinaryHeap},
                     {sp::AlgorithmType::Duan, sp::PriorityQueueType::BinaryHeap},
                     {sp::AlgorithmType::Duan, sp::PriorityQueueType::FibonacciHeap},
                     {sp::AlgorithmType::Duan, sp::PriorityQueueType::CustomBinaryHeap}};
  config.repetitions = 3;

  sp::BenchmarkService service;
  const auto result = service.run(config);

  ASSERT_EQ(result.measurements.size(), 12u);
  for (const auto& m : result.measurements) {
    EXPECT_TRUE(m.matches_reference);
    EXPECT_EQ(m.times_ms.size(), 3u);
    EXPECT_LE(m.min_ms, m.median_ms);
    EXPECT_LE(m.median_ms, m.max_ms);
  }
}

sp::BenchmarkConfig parallelConfig(int threads) {
  sp::BenchmarkConfig config;
  config.graph.type = sp::GraphGeneratorType::Random;
  config.graph.average_degree = 6.0;
  config.vertex_counts = {2000};
  config.variants = {{sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::BinaryHeap},
                     {sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::FibonacciHeap},
                     {sp::AlgorithmType::Dijkstra, sp::PriorityQueueType::CustomBinaryHeap}};
  config.repetitions = 5;
  config.threads = threads;
  return config;
}

TEST(BenchmarkServiceTest, ParallelRepetitionsFillEveryIteration) {
  sp::BenchmarkService service;
  const auto result = service.run(parallelConfig(3));

  EXPECT_GE(result.threads, 1);
  EXPECT_LE(result.threads, 3);
  ASSERT_EQ(result.measurements.size(), 3u);
  for (const auto& m : result.measurements) {
    EXPECT_TRUE(m.matches_reference);
    ASSERT_EQ(m.times_ms.size(), 5u);
    for (double t : m.times_ms) {
      EXPECT_GT(t, 0.0);
    }
  }
}

TEST(BenchmarkServiceTest, SingleThreadUsesOneWorker) {
  sp::BenchmarkService service;
  const auto result = service.run(parallelConfig(1));

  EXPECT_EQ(result.threads, 1);
  for (const auto& m : result.measurements) {
    EXPECT_TRUE(m.matches_reference);
    EXPECT_EQ(m.times_ms.size(), 5u);
  }
}

TEST(SplitIterationsTest, FirstRangesTakeTheRemainder) {
  const auto ranges = sp::splitIterations(5, 3);
  ASSERT_EQ(ranges.size(), 3u);
  EXPECT_EQ(ranges[0].begin, 0);
  EXPECT_EQ(ranges[0].end, 2);
  EXPECT_EQ(ranges[1].begin, 2);
  EXPECT_EQ(ranges[1].end, 4);
  EXPECT_EQ(ranges[2].begin, 4);
  EXPECT_EQ(ranges[2].end, 5);
}

TEST(SplitIterationsTest, NoMoreRangesThanIterations) {
  const auto ranges = sp::splitIterations(2, 4);
  ASSERT_EQ(ranges.size(), 2u);
  EXPECT_EQ(ranges[1].end, 2);
  EXPECT_EQ(sp::splitIterations(4, 0).size(), 1u);
}

TEST(CpuTopologyTest, OneUniqueCpuPerPhysicalCore) {
  const auto workers = sp::benchmarkWorkerCpus();
  ASSERT_FALSE(workers.empty());

  const auto cpus = sp::physicalCoreCpus();
  if (cpus.empty()) {
    EXPECT_EQ(workers.size(), 1u);  // no topology: sequential fallback
    GTEST_SKIP() << "CPU topology not readable (sandbox)";
  }
  EXPECT_TRUE(std::ranges::is_sorted(cpus));
  EXPECT_EQ(std::ranges::adjacent_find(cpus), cpus.end());
  EXPECT_LE(cpus.size(), std::thread::hardware_concurrency());
  for (int cpu : workers) {
    EXPECT_TRUE(std::ranges::find(cpus, cpu) != cpus.end());
  }
}

}  // namespace
