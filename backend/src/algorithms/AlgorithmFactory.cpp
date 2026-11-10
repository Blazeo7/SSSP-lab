#include <memory>
#include <stdexcept>

#include "algorithms/AlgorithmConfig.hpp"
#include "algorithms/AlgorithmFactory.hpp"
#include "algorithms/IAlgorithm.hpp"
#include "algorithms/dijkstra/Dijkstra.hpp"
#include "graph/Graph.hpp"
#include "priority_queue/BoostBinaryHeap.hpp"
#include "priority_queue/BoostFibonacciHeap.hpp"

namespace sp {

std::unique_ptr<IAlgorithm> AlgorithmFactory::create(const AlgorithmConfig& config) {
  Graph graph = buildGraph(config.graph);

  switch (config.algorithm) {
    case AlgorithmType::Dijkstra:
      return createDijkstra(config, std::move(graph));

    default:
      throw std::invalid_argument("Unsupported algorithm");
  }
}

Graph AlgorithmFactory::buildGraph(const GraphConfig& config) {
  Graph graph(config.vertex_count, config.directed);

  for (const auto& edge : config.edges) {
    graph.add_edge(edge.from, edge.to, edge.weight);
  }

  return graph;
}

std::unique_ptr<IAlgorithm> AlgorithmFactory::createDijkstra(const AlgorithmConfig& config,
                                                             Graph graph) {
  switch (config.queue) {
    case PriorityQueueType::BinaryHeap: {
      using Queue = BoostBinaryHeap<QueueEntry, QueueEntryCompare>;
      using Algorithm = Dijkstra<Queue, NullCommandSink>;

      return std::make_unique<Algorithm>(std::move(graph), Queue{}, NullCommandSink{},
                                         config.source);
    }

    case PriorityQueueType::FibonacciHeap: {
      using Queue = BoostFibonacciHeap<QueueEntry, QueueEntryCompare>;
      using Algorithm = Dijkstra<Queue, NullCommandSink>;

      return std::make_unique<Algorithm>(std::move(graph), Queue{}, NullCommandSink{},
                                         config.source);
    }

    default:
      throw std::invalid_argument("Unsupported priority queue");
  }
}

}  // namespace sp
