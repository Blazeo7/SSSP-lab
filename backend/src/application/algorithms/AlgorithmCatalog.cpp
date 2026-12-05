#include "application/algorithms/AlgorithmCatalog.hpp"

#include <algorithm>
#include <stdexcept>

namespace sp {

const std::vector<AvailableAlgorithm>& AlgorithmCatalog::algorithms() {
  static const std::vector<AvailableAlgorithm> algorithms{
      {AlgorithmType::Dijkstra,
       "dijkstra",
       "Dijkstra",
       {PriorityQueueType::BinaryHeap,
        PriorityQueueType::FibonacciHeap,
        PriorityQueueType::CustomBinaryHeap},
       true},
      {AlgorithmType::Duan,
       "duan",
       "Duan et al. (BMSSP)",
       {PriorityQueueType::BinaryHeap,
        PriorityQueueType::FibonacciHeap,
        PriorityQueueType::CustomBinaryHeap},
       false},
  };
  return algorithms;
}

const std::vector<AvailableQueue>& AlgorithmCatalog::queues() {
  static const std::vector<AvailableQueue> queues{
      {PriorityQueueType::BinaryHeap, "binary_heap", "Binary heap (Boost.Heap d_ary_heap<2>)"},
      {PriorityQueueType::FibonacciHeap, "fibonacci_heap", "Fibonacci heap (Boost.Heap)"},
      {PriorityQueueType::CustomBinaryHeap, "custom_binary_heap", "Binary heap (custom, indexed)"},
  };
  return queues;
}

bool AlgorithmCatalog::supports(AlgorithmType algorithm, PriorityQueueType queue) {
  for (const auto& entry : algorithms()) {
    if (entry.type == algorithm) {
      return std::ranges::find(entry.supported_queues, queue) != entry.supported_queues.end();
    }
  }
  return false;
}

bool AlgorithmCatalog::traceable(AlgorithmType algorithm) {
  for (const auto& entry : algorithms()) {
    if (entry.type == algorithm) {
      return entry.traceable;
    }
  }
  return false;
}

std::optional<AlgorithmType> AlgorithmCatalog::parseAlgorithm(std::string_view id) {
  for (const auto& entry : algorithms()) {
    if (entry.id == id) {
      return entry.type;
    }
  }
  return std::nullopt;
}

std::optional<PriorityQueueType> AlgorithmCatalog::parseQueue(std::string_view id) {
  for (const auto& entry : queues()) {
    if (entry.id == id) {
      return entry.type;
    }
  }
  return std::nullopt;
}

std::string_view AlgorithmCatalog::toId(AlgorithmType algorithm) {
  for (const auto& entry : algorithms()) {
    if (entry.type == algorithm) {
      return entry.id;
    }
  }
  throw std::invalid_argument("Algorithm missing from catalog");
}

std::string_view AlgorithmCatalog::toId(PriorityQueueType queue) {
  for (const auto& entry : queues()) {
    if (entry.type == queue) {
      return entry.id;
    }
  }
  throw std::invalid_argument("Priority queue missing from catalog");
}

}  // namespace sp
