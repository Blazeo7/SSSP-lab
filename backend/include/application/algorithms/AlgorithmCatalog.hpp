#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include "application/models/AvailableAlgorithm.hpp"
#include "domain/algorithms/AlgorithmType.hpp"

namespace sp {

// Single registry of what the backend offers. Adding an algorithm or a queue means:
// extend the enum, add an entry here, and add a case to AlgorithmFactory.
class AlgorithmCatalog {
 public:
  static const std::vector<AvailableAlgorithm>& algorithms();
  static const std::vector<AvailableQueue>& queues();

  static bool supports(AlgorithmType algorithm, PriorityQueueType queue);
  static bool traceable(AlgorithmType algorithm);

  static std::optional<AlgorithmType> parseAlgorithm(std::string_view id);
  static std::optional<PriorityQueueType> parseQueue(std::string_view id);

  static std::string_view toId(AlgorithmType algorithm);
  static std::string_view toId(PriorityQueueType queue);
};

}  // namespace sp
