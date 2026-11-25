#pragma once

#include <string>
#include <vector>

#include "domain/algorithms/AlgorithmType.hpp"

namespace sp {

struct AvailableQueue {
  PriorityQueueType type;
  std::string id;
  std::string name;
};

struct AvailableAlgorithm {
  AlgorithmType type;
  std::string id;
  std::string name;
  std::vector<PriorityQueueType> supported_queues;
};

}  // namespace sp
