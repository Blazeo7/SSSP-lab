#include "application/algorithms/AlgorithmFactory.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

#include "domain/algorithms/dijkstra/Dijkstra.hpp"
#include "domain/algorithms/duan/Duan.hpp"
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
  switch (config.queue) {
    case PriorityQueueType::BinaryHeap: {
      using Queue = BoostBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Duan<Queue>>(std::move(graph), Queue{}, config.source);
    }
    case PriorityQueueType::FibonacciHeap: {
      using Queue = BoostFibonacciHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Duan<Queue>>(std::move(graph), Queue{}, config.source);
    }
    case PriorityQueueType::CustomBinaryHeap: {
      using Queue = CustomBinaryHeap<QueueEntry, QueueEntryCompare>;
      return std::make_unique<Duan<Queue>>(std::move(graph), Queue{}, config.source);
    }
  }
  throw std::invalid_argument("Unsupported priority queue");
}

template <typename Sink>
std::unique_ptr<IAlgorithm> createAlgorithm(const AlgorithmConfig& config,
                                            std::shared_ptr<const Graph> graph,
                                            Sink sink) {
  switch (config.algorithm) {
    case AlgorithmType::Dijkstra:
      return createDijkstra(config, std::move(graph), std::move(sink));
    case AlgorithmType::Duan:
      if constexpr (Sink::enabled) {
        throw std::invalid_argument("Duan has no step trace yet");
      } else {
        return createDuan(config, std::move(graph));
      }
  }
  throw std::invalid_argument("Unsupported algorithm");
}

}  // namespace

Graph buildGraph(const GraphConfig& config) {
  Graph graph(config.vertex_count, config.directed);
  for (const auto& edge : config.edges) {
    graph.add_edge(edge.from, edge.to, edge.weight);
  }
  return graph;
}

std::unique_ptr<IAlgorithm> AlgorithmFactory::create(const AlgorithmConfig& config, Graph graph) {
  return create(config, std::make_shared<const Graph>(std::move(graph)));
}

std::unique_ptr<IAlgorithm> AlgorithmFactory::create(const AlgorithmConfig& config,
                                                     std::shared_ptr<const Graph> graph) {
  return createAlgorithm(config, std::move(graph), NullCommandSink{});
}

std::unique_ptr<IAlgorithm> AlgorithmFactory::createTraced(const AlgorithmConfig& config,
                                                           Graph graph,
                                                           std::vector<DijkstraCommand>& trace) {
  return createAlgorithm(config, std::make_shared<const Graph>(std::move(graph)),
                         VectorCommandSink{trace});
}

}  // namespace sp
