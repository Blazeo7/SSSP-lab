#include "application/algorithms/AlgorithmFactory.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

#include "domain/algorithms/dijkstra/Dijkstra.hpp"
#include "domain/algorithms/duan/Duan.hpp"
#include "domain/algorithms/duan/SteppedDuan.hpp"
#include "domain/commands/CommandSink.hpp"
#include "domain/priority_queue/BoostBinaryHeap.hpp"
#include "domain/priority_queue/BoostFibonacciHeap.hpp"
#include "domain/priority_queue/CustomBinaryHeap.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace sp {

namespace {

template <typename Sink>
std::unique_ptr<IAlgorithm> createDijkstra(const AlgorithmConfig& config,
                                           std::shared_ptr<const Graph> graph,
                                           Sink sink) {
  switch (config.queue) {
    case PriorityQueueType::BinaryHeap: {
      using Queue = BoostBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Dijkstra<Queue, Sink>>(std::move(graph), Queue{}, std::move(sink),
                                                     config.source);
    }
    case PriorityQueueType::FibonacciHeap: {
      using Queue = BoostFibonacciHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Dijkstra<Queue, Sink>>(std::move(graph), Queue{}, std::move(sink),
                                                     config.source);
    }
    case PriorityQueueType::CustomBinaryHeap: {
      using Queue = CustomBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Dijkstra<Queue, Sink>>(std::move(graph), Queue{}, std::move(sink),
                                                     config.source);
    }
  }
  throw std::invalid_argument("Unsupported priority queue");
}

std::unique_ptr<IAlgorithm> createDuan(const AlgorithmConfig& config,
                                       std::shared_ptr<const Graph> graph) {
  const DuanParameters parameters =
      config.duan_parameters.value_or(DuanParameters::forVertexCount(graph->vertex_count()));
  switch (config.queue) {
    case PriorityQueueType::BinaryHeap: {
      using Queue = BoostBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Duan<Queue>>(std::move(graph), Queue{}, config.source, parameters);
    }
    case PriorityQueueType::FibonacciHeap: {
      using Queue = BoostFibonacciHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Duan<Queue>>(std::move(graph), Queue{}, config.source, parameters);
    }
    case PriorityQueueType::CustomBinaryHeap: {
      using Queue = CustomBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Duan<Queue>>(std::move(graph), Queue{}, config.source, parameters);
    }
  }
  throw std::invalid_argument("Unsupported priority queue");
}

// The readable, traced Duan for the visualizer.
std::unique_ptr<IAlgorithm> createSteppedDuan(const AlgorithmConfig& config,
                                              std::shared_ptr<const Graph> graph,
                                              std::vector<DuanCommand>& trace) {
  const DuanParameters parameters =
      config.duan_parameters.value_or(DuanParameters::forVertexCount(graph->vertex_count()));
  using Sink = VectorCommandSink<DuanCommand>;
  switch (config.queue) {
    case PriorityQueueType::BinaryHeap: {
      using Queue = BoostBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<SteppedDuan<Queue, Sink>>(std::move(graph), Queue{}, Sink{trace},
                                                        config.source, parameters);
    }
    case PriorityQueueType::FibonacciHeap: {
      using Queue = BoostFibonacciHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<SteppedDuan<Queue, Sink>>(std::move(graph), Queue{}, Sink{trace},
                                                        config.source, parameters);
    }
    case PriorityQueueType::CustomBinaryHeap: {
      using Queue = CustomBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<SteppedDuan<Queue, Sink>>(std::move(graph), Queue{}, Sink{trace},
                                                        config.source, parameters);
    }
  }
  throw std::invalid_argument("Unsupported priority queue");
}

}  // namespace

Graph buildGraph(const GraphConfig& config) {
  Graph graph(config.vertex_count, config.directed);
  for (const auto& edge : config.edges) {
    graph.add_edge(edge.from, edge.to, edge.weight);
  }
  graph.finalize();
  return graph;
}

std::unique_ptr<IAlgorithm> AlgorithmFactory::create(const AlgorithmConfig& config, Graph graph) {
  return create(config, finalized(std::move(graph)));
}

std::unique_ptr<IAlgorithm> AlgorithmFactory::create(const AlgorithmConfig& config,
                                                     std::shared_ptr<const Graph> graph) {
  switch (config.algorithm) {
    case AlgorithmType::Dijkstra:
      return createDijkstra(config, std::move(graph), NullCommandSink{});
    case AlgorithmType::Duan:
      return createDuan(config, std::move(graph));
  }
  throw std::invalid_argument("Unsupported algorithm");
}

std::unique_ptr<IAlgorithm> AlgorithmFactory::createTraced(const AlgorithmConfig& config,
                                                           Graph graph,
                                                           Trace& trace) {
  switch (config.algorithm) {
    case AlgorithmType::Dijkstra: {
      auto& commands = trace.emplace<std::vector<DijkstraCommand>>();
      return createDijkstra(config, finalized(std::move(graph)), VectorCommandSink{commands});
    }
    case AlgorithmType::Duan: {
      auto& commands = trace.emplace<std::vector<DuanCommand>>();
      return createSteppedDuan(config, finalized(std::move(graph)), commands);
    }
  }
  throw std::invalid_argument("Unsupported algorithm");
}

}  // namespace sp
