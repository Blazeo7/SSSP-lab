
#pragma once

#include <string>
#include <vector>

namespace sp {

struct AvailableAlgorithm {
  std::string id;
  std::string name;
  std::vector<std::string> supported_queues;
};

}  // namespace sp
